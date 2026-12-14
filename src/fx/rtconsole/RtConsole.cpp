#include "fx/rtconsole/RtConsole.h"

namespace syntri::rtc
{
using namespace juce;

// =============================================================================================== ajustes
ChannelSettings ChannelSettings::defaultsFor (const String& role)
{
    ChannelSettings s;
    s.mute = role == "original";
    return s;
}

namespace
{
    template <typename T> void putF (DynamicObject* o, const char* k, T v) { o->setProperty (k, v); }
    float getF (const var& v, const char* k, float d) { const auto x = v[k]; return x.isVoid() ? d : (float) (double) x; }
    bool getB (const var& v, const char* k, bool d) { const auto x = v[k]; return x.isVoid() ? d : (bool) x; }
}

var ChannelSettings::toVar() const
{
    auto* o = new DynamicObject();
#define F(x) putF (o, #x, x);
    F (pad) F (trim) F (gate) F (gThr) F (gRng) F (gRel) F (gAtt) F (gHold) F (hpf) F (dEq) F (cOn) F (cThr) F (cRatio) F (cAtt) F (cRel) F (cMk)
    F (cAuto) F (lOn) F (lThr) F (hf) F (hff) F (mid) F (midf) F (lf) F (lff) F (eqColor) F (eq) F (efx) F (fb) F (pan) F (b12) F (b34) F (blr)
    F (pfl) F (solo) F (vol) F (mute) F (lpf) F (res) F (ph) F (phRate) F (fl) F (flRate) F (bits) F (srate) F (tube)
#undef F
    Array<var> bands;
    for (auto& b : eqB)
    {
        auto* e = new DynamicObject();
        e->setProperty ("f", b.f); e->setProperty ("g", b.g); e->setProperty ("q", b.q); e->setProperty ("sh", b.sh);
        bands.add (var (e));
    }
    o->setProperty ("eqB", bands);
    Array<var> in;
    for (auto& i : ins) in.add (i.toVar());
    o->setProperty ("ins", in);
    return var (o);
}

ChannelSettings ChannelSettings::fromVar (const var& v, const String& role)
{
    auto s = defaultsFor (role);
    if (! v.isObject()) return s;
#define FF(x) s.x = getF (v, #x, s.x);
#define BB(x) s.x = getB (v, #x, s.x);
    BB (pad) FF (trim) BB (gate) FF (gThr) FF (gRng) FF (gRel) FF (gAtt) FF (gHold) FF (hpf) BB (dEq) BB (cOn) FF (cThr) FF (cRatio) FF (cAtt) FF (cRel) FF (cMk)
    BB (cAuto) BB (lOn) FF (lThr) FF (hf) FF (hff) FF (mid) FF (midf) FF (lf) FF (lff) FF (eqColor) BB (eq) FF (efx) FF (fb) FF (pan) BB (b12) BB (b34) BB (blr)
    BB (pfl) BB (solo) FF (vol) BB (mute) FF (lpf) FF (res) FF (ph) FF (phRate) FF (fl) FF (flRate) FF (bits) FF (srate) FF (tube)
#undef FF
#undef BB
    s.hf = jlimit (-15.0f, 15.0f, s.hf); s.lf = jlimit (-15.0f, 15.0f, s.lf); s.mid = jlimit (-18.0f, 18.0f, s.mid);
    s.midf = jlimit (150.0f, 8000.0f, s.midf); s.hff = jlimit (3000.0f, 16000.0f, s.hff); s.lff = jlimit (30.0f, 400.0f, s.lff);
    s.eqColor = jlimit (0.0f, 100.0f, s.eqColor);
    if (auto* a = v["eqB"].getArray(); a != nullptr && a->size() == 4)
        for (int i = 0; i < 4; ++i)
            s.eqB[i] = { getF ((*a)[i], "f", s.eqB[i].f), getF ((*a)[i], "g", 0), getF ((*a)[i], "q", s.eqB[i].q), getB ((*a)[i], "sh", s.eqB[i].sh) };
    if (auto* a = v["ins"].getArray())
        for (auto& x : *a) s.ins.push_back (InsertItem::fromVar (x));
    return s;
}

var MasterSettings::toVar() const
{
    auto* o = new DynamicObject();
#define F(x) o->setProperty (#x, x);
    F (vol) F (efxM) F (fbM) F (ret1) F (ret1pan) F (ret2) F (ret2pan) F (soloLvl) F (mon) F (analog) F (machine) F (mQuality) F (mNr)
#undef F
    Array<var> g;
    for (auto& G : groups)
    {
        auto* e = new DynamicObject();
        e->setProperty ("vol", G.vol); e->setProperty ("pan", G.pan); e->setProperty ("mute", G.mute);
        e->setProperty ("hpf", G.hpf); e->setProperty ("lpf", G.lpf); e->setProperty ("hf", G.hf); e->setProperty ("hff", G.hff);
        e->setProperty ("mid", G.mid); e->setProperty ("midf", G.midf); e->setProperty ("lf", G.lf); e->setProperty ("lff", G.lff);
        e->setProperty ("cOn", G.cOn); e->setProperty ("cThr", G.cThr); e->setProperty ("cRatio", G.cRatio); e->setProperty ("cAtt", G.cAtt);
        e->setProperty ("cRel", G.cRel); e->setProperty ("cMk", G.cMk);
        Array<var> gi; for (auto& i : G.ins) gi.add (i.toVar());
        e->setProperty ("ins", gi);
        g.add (var (e));
    }
    o->setProperty ("groups", g);
    Array<var> in;
    for (auto& i : ins) in.add (i.toVar());
    o->setProperty ("ins", in);
    auto* d = new DynamicObject();
    d->setProperty ("time", dub.time); d->setProperty ("fb", dub.fb); d->setProperty ("tone", dub.tone); d->setProperty ("hpf", dub.hpf);
    d->setProperty ("spring", dub.spring); d->setProperty ("ret", dub.ret); d->setProperty ("sirenLvl", dub.sirenLvl); d->setProperty ("pitch", dub.pitch);
    d->setProperty ("rate", dub.rate); d->setProperty ("depth", dub.depth);
    o->setProperty ("dub", var (d));
    auto* c = new DynamicObject();
    c->setProperty ("vol", dubCh.vol); c->setProperty ("pan", dubCh.pan); c->setProperty ("mute", dubCh.mute); c->setProperty ("lf", dubCh.lf);
    c->setProperty ("hf", dubCh.hf); c->setProperty ("lpf", dubCh.lpf);
    o->setProperty ("dubCh", var (c));
    if (! matchBands.empty())
    {
        auto* mt = new DynamicObject();
        mt->setProperty ("on", matchOn); mt->setProperty ("gain", matchGain); mt->setProperty ("ref", matchRef);
        Array<var> bands;
        for (auto& [f, g2] : matchBands) { auto* b = new DynamicObject(); b->setProperty ("f", f); b->setProperty ("gain", g2); bands.add (var (b)); }
        mt->setProperty ("bands", bands);
        o->setProperty ("match", var (mt));
    }
    return var (o);
}

MasterSettings MasterSettings::fromVar (const var& v)
{
    MasterSettings m;
    if (! v.isObject()) return m;
#define FF(x) m.x = getF (v, #x, m.x);
    FF (vol) FF (efxM) FF (fbM) FF (ret1) FF (ret1pan) FF (ret2) FF (ret2pan) FF (soloLvl) FF (analog)
#undef FF
    if (v["mon"].isString()) m.mon = v["mon"].toString();
    if (v["machine"].isString()) m.machine = v["machine"].toString();
    if (v["mQuality"].isString()) m.mQuality = v["mQuality"].toString();
    m.mNr = getB (v, "mNr", true);
    if (auto* a = v["groups"].getArray(); a != nullptr && a->size() == 4)
        for (int i = 0; i < 4; ++i)
        {
            const auto& x = (*a)[i];
            auto& G = m.groups[i];
            G.vol = getF (x, "vol", 0); G.pan = getF (x, "pan", i % 2 ? 1.0f : -1.0f); G.mute = getB (x, "mute", false);
            G.hpf = getF (x, "hpf", 20); G.lpf = getF (x, "lpf", 20000); G.hf = getF (x, "hf", 0); G.hff = getF (x, "hff", 10000);
            G.mid = getF (x, "mid", 0); G.midf = getF (x, "midf", 1000); G.lf = getF (x, "lf", 0); G.lff = getF (x, "lff", 100);
            G.cOn = getB (x, "cOn", false); G.cThr = getF (x, "cThr", -18); G.cRatio = getF (x, "cRatio", 3); G.cAtt = getF (x, "cAtt", 10);
            G.cRel = getF (x, "cRel", 150); G.cMk = getF (x, "cMk", 0);
            if (auto* ia = x["ins"].getArray()) for (auto& it : *ia) G.ins.push_back (InsertItem::fromVar (it));
        }
    if (auto* a = v["ins"].getArray())
        for (auto& x : *a) m.ins.push_back (InsertItem::fromVar (x));
    const auto d = v["dub"];
    if (d.isObject())
    {
        if (d["time"].isString()) m.dub.time = d["time"].toString();
        m.dub.fb = getF (d, "fb", m.dub.fb); m.dub.tone = getF (d, "tone", m.dub.tone); m.dub.hpf = getF (d, "hpf", m.dub.hpf);
        m.dub.spring = getF (d, "spring", m.dub.spring); m.dub.ret = getF (d, "ret", m.dub.ret); m.dub.sirenLvl = getF (d, "sirenLvl", m.dub.sirenLvl);
        m.dub.pitch = getF (d, "pitch", 0); m.dub.rate = getF (d, "rate", 1); m.dub.depth = getF (d, "depth", 1);
    }
    const auto c = v["dubCh"];
    if (c.isObject())
        m.dubCh = { getF (c, "vol", 0), getF (c, "pan", 0), getF (c, "lf", 0), getF (c, "hf", 0), getF (c, "lpf", 20000), getB (c, "mute", false) };
    const auto mt = v["match"];
    if (auto* a = mt["bands"].getArray())
    {
        m.matchOn = getB (mt, "on", false); m.matchGain = getF (mt, "gain", 0); m.matchRef = mt["ref"].toString();
        for (auto& b : *a) m.matchBands.push_back ({ getF (b, "f", 1000), getF (b, "gain", 0) });
    }
    return m;
}

namespace
{
    String insSignature (const std::vector<InsertItem>& ins)
    {
        String s;
        for (auto& i : ins) if (i.isNative() && ! i.bypass) s << i.native << ";";
        return s;
    }

    std::vector<std::unique_ptr<NativeNode>> buildNatives (const std::vector<InsertItem>& ins, double sr, int block, double bpm)
    {
        std::vector<std::unique_ptr<NativeNode>> v;
        for (auto& i : ins)
        {
            if (! i.isNative() || i.bypass) continue;
            auto n = std::make_unique<NativeNode> (i.native);
            n->prepare (sr, block, bpm);
            n->setParams (i.p);
            v.push_back (std::move (n));
        }
        return v;
    }

    void updateNatives (std::vector<std::unique_ptr<NativeNode>>& nodes, const std::vector<InsertItem>& ins)
    {
        size_t k = 0;
        for (auto& i : ins)
        {
            if (! i.isNative() || i.bypass) continue;
            if (k < nodes.size()) nodes[k]->setParams (i.p);
            ++k;
        }
    }

    inline float peakOf (const float* d, int n) { float p = 0; for (int i = 0; i < n; ++i) p = jmax (p, std::abs (d[i])); return p; }
    inline float rmsOf (const float* d, int n) { double s = 0; for (int i = 0; i < n; ++i) s += (double) d[i] * d[i]; return n > 0 ? (float) std::sqrt (s / n) : 0.0f; }
}

// =============================================================================================== canal
struct Console::Strip
{
    ChannelSettings s, live;
    SpinLock lock; bool dirty = false;
    std::vector<std::unique_ptr<NativeNode>> ins, pendingIns; bool insPending = false; String insSig;
    Smooth pad, trim; TubeStage tube; Crusher crush; SBiquad hpf; SBiquad peq[4]; Fat fat;
    SBiquad lf, lfRes, lfDip, mid, hf, hfRes; EqDrive drive; SBiquad lpf;
    Biquad phAp[4]; Lfo phLfo; Smooth phWet, phDry;
    Delay flDl; CycleFb flFb; Lfo flLfo; Smooth flWet, flDry;
    Smooth fader, mute, pfl, fbSend, efxSend, dubSend, to12, to34, toLR; Panner pan;
    AudioBuffer<float> work, tmp, panned;
    bool eqBuilt = false;

    void prepare (double sr, int block)
    {
        work.setSize (2, block); tmp.setSize (2, block); panned.setSize (2, block);
        for (auto* p : { &pad, &trim, &phWet, &phDry, &flWet, &flDry, &fader, &mute, &pfl, &fbSend, &efxSend, &to12, &to34, &toLR })
            p->prepare (sr);
        dubSend.prepare (sr, 0.008);
        pad.jump (1); trim.jump (1); phWet.jump (0); phDry.jump (1); flWet.jump (0); flDry.jump (1);
        fader.jump (1); mute.jump (1); pfl.jump (0); fbSend.jump (0); efxSend.jump (0); dubSend.jump (0);
        to12.jump (0); to34.jump (0); toLR.jump (1);
        pan.prepare (sr);
        tube.prepare (sr, block, false);
        crush.prepare (sr);
        hpf.prepare (sr, BQ::highpass, 20, 0.707f);
        for (int i = 0; i < 4; ++i) peq[i].prepare (sr, BQ::peaking, 1000, 1, 0);
        fat.prepare (sr);
        lf.prepare (sr, BQ::lowshelf, 80); lfRes.prepare (sr, BQ::peaking, 80, 0.9f); lfDip.prepare (sr, BQ::peaking, 240, 1.1f);
        mid.prepare (sr, BQ::peaking, 1000, 0.9f); hf.prepare (sr, BQ::highshelf, 12000); hfRes.prepare (sr, BQ::peaking, 15000, 1.3f);
        drive.prepare (sr, block);
        lpf.prepare (sr, BQ::lowpass, 20000, 0.7f);
        for (auto& a : phAp) a.prepare (sr);
        phLfo.prepare (sr, 0.5f);
        flDl.prepare (sr, 0.05, true);
        flLfo.prepare (sr, 440);
        for (auto& n : ins) n->prepare (sr, block, 120);
        dirty = true;
    }

    /** aplica los ajustes al estado del hilo de audio (valores objetivo de las rampas) */
    void apply (bool anyPfl, bool anySolo)
    {
        auto& c = live;
        pad.set (c.pad ? dbToGain (-30) : 1.0f); trim.set (dbToGain (c.trim));
        tube.set (c.tube);
        crush.bits = c.bits; crush.rate = c.srate;
        hpf.setTargets (c.hpf, 0.707f, 0);
        for (int i = 0; i < 4; ++i)
        {
            const auto& b = c.eqB[i];
            const BQ ty = (i == 0 || i == 3) && b.sh ? (i == 0 ? BQ::lowshelf : BQ::highshelf) : BQ::peaking;
            peq[i].type = ty; peq[i].setTargets (b.f, b.q, b.g);
        }
        fat.gate = { c.gate, c.gThr, c.gRng, c.gAtt, c.gHold, c.gRel };
        fat.comp = { c.cOn, c.cThr, c.cRatio, 6, c.cAtt, c.cRel, c.cMk, c.cAuto };
        fat.lim = { c.lOn, c.lThr };
        const float lfv = c.eq ? c.lf : 0, mdv = c.eq ? c.mid : 0, hfv = c.eq ? c.hf : 0;
        lf.setTargets (c.lff, 1, lfv);
        lfRes.setTargets (c.lff * 0.9f, 0.9f, lfv > 0 ? lfv * 0.3f : lfv * 0.1f);
        lfDip.setTargets (jmin (900.0f, c.lff * 3), 1.1f, lfv > 0 ? -lfv * 0.18f : 0);
        mid.setTargets (c.midf, 0.55f + std::abs (mdv) / 18.0f * 1.6f, mdv);
        hf.setTargets (c.hff, 1, hfv);
        hfRes.setTargets (jmin (19000.0f, c.hff * 1.35f), 1.3f, hfv > 0 ? hfv * 0.22f : 0);
        drive.set (c.eq ? c.eqColor : 0, jmax (0.0f, lfv) + jmax (0.0f, mdv) + jmax (0.0f, hfv));
        lpf.setTargets (jmin (20000.0f, c.lpf), c.res, 0);
        const float phA = c.ph / 100, flA = c.fl / 100;
        phWet.set (phA * 0.9f); phDry.set (1 - phA * 0.45f); phLfo.freq.set (c.phRate);
        flWet.set (flA * 0.8f); flDry.set (1 - flA * 0.35f); flLfo.freq.set (c.flRate);
        pfl.set (anyPfl && c.pfl ? 1.0f : 0.0f);
        fbSend.set (sendGain (c.fb));
        fader.set (c.vol <= -59.9f ? 0.0f : dbToGain (c.vol));
        mute.set (c.mute || (anySolo && ! c.solo) ? 0.0f : 1.0f);
        efxSend.set (sendGain (c.efx));
        pan.pan.set (c.pan);
        to12.set (c.b12 ? 1.0f : 0.0f); to34.set (c.b34 ? 1.0f : 0.0f); toLR.set (c.blr ? 1.0f : 0.0f);
    }

    bool eqActive() const { return live.eq && (std::abs (live.lf) > 0.05f || std::abs (live.mid) > 0.05f || std::abs (live.hf) > 0.05f); }
};

// =============================================================================================== DUB FX
static const StringArray& sirens() { static const StringArray k { "classic", "alarm", "rise", "ufo", "wobble", "zap" }; return k; }
static const StringArray& hits() { static const StringArray k { "laser", "horn", "shot", "drop", "snare", "thunder" }; return k; }
const StringArray& Console::sirenKinds() { return sirens(); }
const StringArray& Console::hitKinds() { return hits(); }

String Console::dubKindName (const String& k)
{
    static const std::map<String, String> names {
        { "classic", "Sirena clasica" }, { "alarm", "Alarma" }, { "rise", "Subida" }, { "ufo", "Ovni" }, { "wobble", "Wobble" }, { "zap", "Pulsos" },
        { "laser", "Laser" }, { "horn", "Bocina" }, { "shot", "Disparo" }, { "drop", "Bajada" }, { "snare", "Caja dub" }, { "thunder", "Trueno" } };
    if (auto it = names.find (k); it != names.end()) return it->second;
    return k;
}

struct Console::Voice
{
    bool active = false; int id = 0; String kind;
    double t = 0, len = -1, stopAt = -1, relFrom = 0; float relLevel = 0;
    double k = 1; float rateMul = 1, depthMul = 1;
    double ph[3] {}, lph = 0;
    double baseF = 0;      // frecuencia (sirena "rise" va subiendo)
    Biquad filt;
    Random rnd;
    // ---- parametros de las sirenas
    struct S { int wave; float f; int lfoWave; float rate, depth, rise; bool lp; };
    static S siren (const String& k)
    {
        if (k == "alarm") return { 1, 720, 1, 2.2f, 340, 0, false };
        if (k == "rise") return { 2, 300, 0, 7, 30, 5, false };
        if (k == "ufo") return { 3, 900, 0, 0.6f, 700, 0, false };
        if (k == "wobble") return { 2, 110, 0, 3, 60, 0, true };
        if (k == "zap") return { 1, 1100, 2, 9, 900, 0, false };
        return { 1, 620, 0, 6, 280, 0, false };
    }
    static double wave (int w, double ph)
    {
        ph -= std::floor (ph);
        switch (w)
        {
            case 1: return ph < 0.5 ? 1.0 : -1.0;
            case 2: return 2.0 * ph - 1.0;
            case 3: return ph < 0.25 ? 4 * ph : ph < 0.75 ? 2 - 4 * ph : 4 * ph - 4;
            default: return std::sin (2 * kPi * ph);
        }
    }
    static double expRamp (double v0, double v1, double t0, double t1, double t)
    {
        if (t <= t0) return v0;
        if (t >= t1) return v1;
        return v0 * std::pow (v1 / v0, (t - t0) / (t1 - t0));
    }
    /** envolvente "env" de Retracker: sube exponencial en 12 ms al pico, cae al final */
    static double env (double t, double peak, double endAt)
    {
        double g = expRamp (0.0001, peak, 0, 0.012, t);
        if (endAt > 0 && t >= jmax (0.013, endAt - 0.05)) g = expRamp (peak, 0.0001, jmax (0.013, endAt - 0.05), endAt, t);
        return g;
    }
    float next (double sr)
    {
        const double dt = 1.0 / sr;
        double y = 0;
        if (sirens().contains (kind))
        {
            const auto p = siren (kind);
            const double lfo = wave (p.lfoWave, lph);
            lph += p.rate * rateMul * dt;
            double f0 = p.f * k;
            if (p.rise > 0) { baseF += (p.f * k * p.rise - baseF) * (1.0 - std::exp (-dt / 1.2)); f0 = baseF; }
            const double f = f0 + lfo * p.depth * depthMul * k;
            double s = wave (p.wave, ph[0]);
            ph[0] += jmax (0.0, f) * dt;
            if (p.lp)
            {
                filt.set (BQ::lowpass, (float) jmax (10.0, 600 + lfo * 500), 8, 0);
                s = filt.tick ((float) s, 0);
            }
            y = s * env (t, 0.3, -1);
        }
        else if (kind == "laser")
        {
            for (int i = 0; i < 3; ++i)
            {
                const double t0 = i * 0.2;
                if (t < t0 || t > t0 + 0.2) continue;
                const double f = expRamp (2600 * k, 110 * k, t0, t0 + 0.18, t);
                ph[i] += f * dt;
                y += std::sin (2 * kPi * ph[i]) * env (t - t0, 0.35, 0.19);
            }
        }
        else if (kind == "horn")
        {
            const double hz[3] = { 466, 587, 698 };
            double s = 0;
            for (int i = 0; i < 3; ++i) { s += wave (2, ph[i]); ph[i] += hz[i] * k * dt; }
            s = filt.tick ((float) s, 0);
            double g = 0.0001;
            const double seg[3][2] = { { 0, 0.12 }, { 0.18, 0.3 }, { 0.36, 0.95 } };
            for (auto& sg : seg)
            {
                if (t < sg[0]) continue;
                if (t < sg[0] + 0.01) g = expRamp (0.0001, 0.16, sg[0], sg[0] + 0.01, t);
                else if (t < sg[1] - 0.02) g = 0.16;
                else g = expRamp (0.16, 0.0001, sg[1] - 0.02, sg[1], t);
            }
            y = s * g;
        }
        else if (kind == "shot" || kind == "snare" || kind == "thunder")
        {
            double s = filt.tick (rnd.nextFloat() * 2.0f - 1.0f, 0);
            double g;
            if (kind == "thunder") g = t < 0.25 ? expRamp (0.0001, 0.8, 0, 0.25, t) : expRamp (0.8, 0.0001, 0.25, len, t);
            else g = expRamp (0.9, 0.0001, 0, len, t);
            if (kind == "snare") { s += wave (3, ph[0]) * env (t, 0.6, 0.12); ph[0] += 190 * k * dt; }
            y = s * g;
        }
        else if (kind == "drop")
        {
            const double f = expRamp (170 * k, 34 * k, 0, 0.9, t);
            ph[0] += f * dt;
            y = std::sin (2 * kPi * ph[0]) * env (t, 0.9, len);
        }
        if (stopAt >= 0 && t >= stopAt)
        {
            // stop(): rampa exponencial a silencio en 60 ms desde el nivel actual
            const double g = expRamp (1.0, 0.0001, stopAt, stopAt + 0.06, t);
            y *= g;
            if (t > stopAt + 0.08) active = false;
        }
        if (len > 0 && t > len + 0.05) active = false;
        t += dt;
        return (float) y;
    }
};

struct Console::DubFx
{
    SBiquad hp, lp, cLf, cHf, cLp;
    Delay dl; CycleFb cyc;
    Shaper sat;
    Smooth fb, springIn, ret, sirenGain, cFader, cMute, dlTime;
    Panner cPan;
    Convolver spring;
    Voice voices[16];
    int nextId = 1;
    AbstractFifo cmdFifo { 64 };
    struct Cmd { int type; int id; char kind[12]; };   // 0 = empezar, 1 = parar
    Cmd cmds[64];
    AudioBuffer<float> in, wet, sp, chan, sir;
    float pitch = 0, rate = 1, depth = 1;
};

// =============================================================================================== consola
Console::Console()
{
    for (auto& g : gateOpen) g = true;
    dubFx = std::make_unique<DubFx>();
}

Console::~Console() = default;

void Console::prepare (double sampleRate, int maxBlock)
{
    sr = sampleRate; block = jmax (64, maxBlock);
    for (auto* b : { &bus12, &bus34, &efxBus, &fbBus, &pflBus, &dubIn, &stereoIn, &work, &tmp, &tmp2, &grpTmp })
        b->setSize (2, block);
    tapBuf.setSize (TapeMachine::numTracks, block);
    for (auto& s : strips) s->prepare (sr, block);
    for (auto* p : { &masterGain, &efxM, &fbM, &ret1, &ret2, &soloLvl, &monSt, &monEfx, &monFb, &monPfl })
        p->prepare (sr);
    masterGain.jump (1); efxM.jump (1); fbM.jump (1); ret1.jump (1); ret2.jump (dbToGain (-6)); soloLvl.jump (1);
    monSt.jump (1); monEfx.jump (0); monFb.jump (0); monPfl.jump (0);
    ret1Pan.prepare (sr); ret2Pan.prepare (sr);
    for (int i = 0; i < 4; ++i)
    {
        grpFader[i].prepare (sr); grpFader[i].jump (1); grpPan[i].prepare (sr, i % 2 ? 1.0f : -1.0f);
        auto& G = grp[i];
        G.hp.prepare (sr, BQ::highpass, 20, 0.707f); G.lp.prepare (sr, BQ::lowpass, 20000, 0.707f);
        G.lf.prepare (sr, BQ::lowshelf, 100); G.mid.prepare (sr, BQ::peaking, 1000, 0.9f); G.hf.prepare (sr, BQ::highshelf, 10000);
        G.comp.prepare (sr);
        G.ins = buildNatives (master.groups[i].ins, sr, block, bpmNow);
        G.sig = insSignature (master.groups[i].ins);
    }
    reverb.prepare (sr, block);
    reverb.load (noiseImpulse (sr, 2.4, 3.2, 4242), sr);
    for (int i = 0; i < 10; ++i) matchBq[i].prepare (sr, BQ::peaking, 1000, 1.1f, 0);
    matchG.prepare (sr); matchG.jump (1);
    echo.prepare (sr, 4.0, true);
    echoLp.prepare (sr); echoLp.set (BQ::lowpass, 5000, 1, 0);
    analog.prepare (sr, block, true);
    machine.prepare (sr);
    masterIns = buildNatives (master.ins, sr, block, bpmNow);
    masterInsSig = insSignature (master.ins);
    // dub
    auto& d = *dubFx;
    d.hp.prepare (sr, BQ::highpass, 180, 0.7f);
    d.lp.prepare (sr, BQ::lowpass, 2600, 0.8f);
    d.dl.prepare (sr, 4.0, true);
    d.sat.prepare (sr, block);
    d.sat.curve.resize (1024);
    for (int i = 0; i < 1024; ++i) { const double x = i / 511.5 - 1; d.sat.curve[(size_t) i] = (float) (std::tanh (1.6 * x) / std::tanh (1.6)); }
    for (auto* p : { &d.fb, &d.springIn, &d.ret, &d.sirenGain, &d.cFader, &d.cMute, &d.dlTime }) p->prepare (sr);
    d.fb.jump (0.6f); d.springIn.jump (0.35f); d.ret.jump (1); d.sirenGain.jump (dbToGain (-8)); d.cFader.jump (1); d.cMute.jump (1);
    d.dlTime.jump ((float) (60.0 / bpmNow * 1.5 * sr));
    d.cLf.prepare (sr, BQ::lowshelf, 100); d.cHf.prepare (sr, BQ::highshelf, 10000); d.cLp.prepare (sr, BQ::lowpass, 20000, 0.7f);
    d.cPan.prepare (sr);
    d.spring.prepare (sr, block);
    d.spring.load (springImpulse (sr, 9191), sr);
    for (auto* b : { &d.in, &d.wet, &d.sp, &d.chan, &d.sir }) b->setSize (2, block);
    masterDirty = true;
}

void Console::setNumChannels (int n)
{
    n = jlimit (0, maxChannels, n);
    while ((int) strips.size() < n)
    {
        auto s = std::make_unique<Strip>();
        if (sr > 0) s->prepare (sr, block);
        strips.push_back (std::move (s));
    }
    numCh = n;
}

void Console::setChannel (int i, const ChannelSettings& c)
{
    if (! isPositiveAndBelow (i, (int) strips.size())) return;
    auto& st = *strips[(size_t) i];
    const auto sig = insSignature (c.ins);
    if (sig != st.insSig)
    {
        auto nodes = buildNatives (c.ins, sr, block, bpmNow);
        const SpinLock::ScopedLockType sl (st.lock);
        st.pendingIns = std::move (nodes);
        st.insPending = true;
        st.insSig = sig;
    }
    else updateNatives (st.ins, c.ins);
    const SpinLock::ScopedLockType sl (st.lock);
    st.s = c;
    st.dirty = true;
}

void Console::setMaster (const MasterSettings& m)
{
    const auto sig = insSignature (m.ins);
    if (sig != masterInsSig)
    {
        auto nodes = buildNatives (m.ins, sr, block, bpmNow);
        const SpinLock::ScopedLockType sl (masterLock);
        pendingMasterIns = std::move (nodes);
        masterInsPending = true;
        masterInsSig = sig;
    }
    else updateNatives (masterIns, m.ins);
    for (int g = 0; g < 4; ++g)
    {
        const auto gs = insSignature (m.groups[g].ins);
        if (gs != grp[g].sig)
        {
            auto nodes = buildNatives (m.groups[g].ins, sr, block, bpmNow);
            const SpinLock::ScopedLockType sl (masterLock);
            grp[g].pending = std::move (nodes); grp[g].insPending = true; grp[g].sig = gs;
        }
        else updateNatives (grp[g].ins, m.groups[g].ins);
    }
    const SpinLock::ScopedLockType sl (masterLock);
    master = m;
    masterDirty = true;
}

void Console::setBpm (double b)
{
    bpmNow = jmax (20.0, b);
    const SpinLock::ScopedLockType sl (masterLock);
    masterDirty = true;
}

float Console::fatGr (int c) const { return isPositiveAndBelow (c, (int) strips.size()) ? strips[(size_t) c]->fat.meterGr.load() : 0.0f; }
float Console::fatLim (int c) const { return isPositiveAndBelow (c, (int) strips.size()) ? strips[(size_t) c]->fat.meterLim.load() : 0.0f; }

float Console::groupGr (int g) const { return isPositiveAndBelow (g, 4) && master.groups[g].cOn ? jmax (-30.0f, grp[g].comp.meterGr.load()) : 0.0f; }

float Console::insertGr (int channel, int slot) const
{
    if (channel <= -2 && channel >= -5)
    {
        const auto& G = grp[-2 - channel];
        return isPositiveAndBelow (slot, (int) G.ins.size()) ? G.ins[(size_t) slot]->gainReduction() : 0.0f;
    }
    if (channel < 0)
        return isPositiveAndBelow (slot, (int) masterIns.size()) ? masterIns[(size_t) slot]->gainReduction() : 0.0f;
    if (! isPositiveAndBelow (channel, (int) strips.size())) return 0.0f;
    auto& st = *strips[(size_t) channel];
    return isPositiveAndBelow (slot, (int) st.ins.size()) ? st.ins[(size_t) slot]->gainReduction() : 0.0f;
}

void Console::applyMasterLive()
{
    auto& m = masterLive;
    masterGain.set (m.vol <= -59.9f ? 0.0f : dbToGain (m.vol));
    efxM.set (dbToGain (m.efxM)); fbM.set (dbToGain (m.fbM));
    ret1.set (m.ret1 <= -39.9f ? 0.0f : dbToGain (m.ret1)); ret1Pan.pan.set (m.ret1pan);
    ret2.set (m.ret2 <= -39.9f ? 0.0f : dbToGain (m.ret2)); ret2Pan.pan.set (m.ret2pan);
    soloLvl.set (dbToGain (m.soloLvl));
    for (int i = 0; i < 4; ++i)
    {
        const auto& G = m.groups[i];
        grpFader[i].set (G.mute || G.vol <= -59.9f ? 0.0f : dbToGain (G.vol));
        grpPan[i].pan.set (G.pan);
        auto& D = grp[i];
        D.hp.setTargets (G.hpf, 0.707f, 0); D.lp.setTargets (G.lpf, 0.707f, 0);
        D.lf.setTargets (G.lff, 1, G.lf); D.mid.setTargets (G.midf, 0.55f + std::abs (G.mid) / 18.0f * 1.6f, G.mid); D.hf.setTargets (G.hff, 1, G.hf);
        D.comp.p = { false, G.cThr, G.cRatio, 6, G.cAtt, G.cRel, 0, true, 0, 1, G.cMk, 0, -60, 40, 4, 0 };
    }
    for (int i = 0; i < 10; ++i)
    {
        if (i < (int) m.matchBands.size())
        {
            const auto [f, gg] = m.matchBands[(size_t) i];
            matchBq[i].type = f < 40 ? BQ::lowshelf : f > 12000 ? BQ::highshelf : BQ::peaking;
            matchBq[i].setTargets (f, 1.1f, m.matchOn ? gg : 0.0f);
        }
        else matchBq[i].setTargets (1000, 1.1f, 0);
    }
    matchG.set (m.matchOn ? dbToGain (m.matchGain) : 1.0f);
    analog.set (m.analog);
    machine.set (m.machine, m.mQuality, m.mNr);
    // dub
    auto& d = *dubFx;
    const auto& D = m.dub;
    static const std::map<String, double> divs { { "1/8", 0.5 }, { "1/4", 1 }, { "3/8", 1.5 }, { "1/2", 2 }, { "3/4", 3 } };
    const double div = divs.count (D.time) ? divs.at (D.time) : 1.5;
    d.dlTime.set ((float) (jmin (3.9, 60.0 / bpmNow * div) * sr));
    d.fb.set (killEcho.load() ? 0.0f : jmin (0.97f, D.fb));
    d.lp.setTargets (D.tone, 0.8f, 0); d.hp.setTargets (D.hpf, 0.7f, 0);
    d.springIn.set (D.spring);
    d.ret.set (D.ret <= -39.9f ? 0.0f : dbToGain (D.ret));
    d.sirenGain.set (dbToGain (D.sirenLvl));
    d.pitch = D.pitch; d.rate = D.rate; d.depth = D.depth;
    const auto& C = m.dubCh;
    d.cLf.setTargets (100, 1, C.lf); d.cHf.setTargets (10000, 1, C.hf); d.cLp.setTargets (jmin (20000.0f, C.lpf), 0.7f, 0);
    d.cPan.pan.set (C.pan); d.cMute.set (C.mute ? 0.0f : 1.0f); d.cFader.set (C.vol <= -59.9f ? 0.0f : dbToGain (C.vol));
}

int Console::dubStart (const String& kind)
{
    poke = true;
    auto& d = *dubFx;
    const int id = d.nextId++;
    int s1, n1, s2, n2;
    d.cmdFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 + n2 > 0)
    {
        auto& c = d.cmds[n1 > 0 ? s1 : s2];
        c.type = 0; c.id = id;
        kind.copyToUTF8 (c.kind, sizeof (c.kind));
        d.cmdFifo.finishedWrite (1);
    }
    return id;
}

void Console::dubStop (int voiceId)
{
    auto& d = *dubFx;
    int s1, n1, s2, n2;
    d.cmdFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 + n2 > 0)
    {
        auto& c = d.cmds[n1 > 0 ? s1 : s2];
        c.type = 1; c.id = voiceId; c.kind[0] = 0;
        d.cmdFifo.finishedWrite (1);
    }
}

void Console::dubThrow (int channel, bool on)
{
    poke = true;
    if (! isPositiveAndBelow (channel, (int) strips.size())) return;
    strips[(size_t) channel]->dubSend.set (on ? 1.0f : 0.0f);
}

void Console::dubKill (bool on)
{
    killEcho = on;
    const SpinLock::ScopedLockType sl (masterLock);
    masterDirty = true;
}

void Console::resetTails()
{
    echo.clear(); echoFb.clear(); dubFx->cyc.clear();
    dubFx->dl.clear();
    reverb.reset();
    dubFx->spring.reset();
    for (auto& v : dubFx->voices) v.active = false;
}

// =============================================================================================== proceso
void Console::process (const float* const* inL, const float* const* inR, const bool* monoIn, int n, float* outL, float* outR)
{
    if (n <= 0) return;
    if (n > block)
    {
        // por si el dispositivo entrega un bloque mayor del previsto: se parte en trozos
        for (int done = 0; done < n; done += block)
        {
            const int m = jmin (block, n - done);
            std::vector<const float*> l ((size_t) numCh), r ((size_t) numCh);
            for (int c = 0; c < numCh; ++c) { l[(size_t) c] = inL[c] ? inL[c] + done : nullptr; r[(size_t) c] = inR[c] ? inR[c] + done : nullptr; }
            process (l.data(), r.data(), monoIn, m, outL + done, outR + done);
        }
        return;
    }
    const bool snapping = snapNext;
    if (snapping) Smooth::snap = true;
    // ---- ajustes del master
    {
        const SpinLock::ScopedTryLockType sl (masterLock);
        if (sl.isLocked())
        {
            if (masterInsPending) { std::swap (masterIns, pendingMasterIns); masterInsPending = false; }
            for (auto& G : grp) if (G.insPending) { std::swap (G.ins, G.pending); G.insPending = false; }
            if (masterDirty) { masterLive = master; masterDirty = false; applyMasterLive(); }
        }
    }
    bool anyPfl = false, anySolo = false;
    for (int c = 0; c < numCh; ++c) { anyPfl = anyPfl || strips[(size_t) c]->live.pfl; anySolo = anySolo || strips[(size_t) c]->live.solo; }
    const bool soloChanged = anyPfl != lastPfl || anySolo != lastSolo;
    lastPfl = anyPfl; lastSolo = anySolo;

    for (auto* b : { &bus12, &bus34, &efxBus, &fbBus, &pflBus, &dubIn, &stereoIn }) b->clear (0, n);
    auto* tapeM = tape.load();
    const bool taps = tapeM != nullptr && tapeM->wantsTaps() && tapBuf.getNumSamples() >= n;
    int tapCode[TapeMachine::numTracks];
    if (taps) { tapBuf.clear (0, n); for (int k = 0; k < TapeMachine::numTracks; ++k) tapCode[k] = tapeM->sourceCode (k); }
    auto tapMono = [&] (int code, const float* a, const float* b) {   // la RT-8 graba en mono (como Retracker)
        if (! taps) return;
        for (int k = 0; k < TapeMachine::numTracks; ++k)
            if (tapCode[k] == code)
            {
                float* d = tapBuf.getWritePointer (k);
                if (b == nullptr || b == a) FloatVectorOperations::copy (d, a, n);
                else for (int i = 0; i < n; ++i) d[i] = 0.5f * (a[i] + b[i]);
            }
    };
    // en Web Audio un bus es mono si todo lo que le llega es mono (cambia la ley del paneo de su retorno)
    bool fbMono = true;

    // ---- canales
    for (int c = 0; c < numCh; ++c)
    {
        auto& st = *strips[(size_t) c];
        {
            const SpinLock::ScopedTryLockType sl (st.lock);
            if (sl.isLocked())
            {
                if (st.insPending) { std::swap (st.ins, st.pendingIns); st.insPending = false; }
                if (st.dirty) { st.live = st.s; st.dirty = false; st.apply (anyPfl, anySolo); }
                else if (soloChanged) st.apply (anyPfl, anySolo);
            }
        }
        const auto& s = st.live;
        float* x[2] = { st.work.getWritePointer (0), st.work.getWritePointer (1) };
        bool mono = monoIn != nullptr ? monoIn[c] : false;
        if (inL[c] == nullptr) { st.work.clear (0, n); mono = true; }
        else
        {
            FloatVectorOperations::copy (x[0], inL[c], n);
            if (! mono && inR[c] != nullptr) FloatVectorOperations::copy (x[1], inR[c], n);
            else mono = true;
        }
        // pad y ganancia
        for (int i = 0; i < n; ++i)
        {
            const float g = st.pad.next() * st.trim.next();
            x[0][i] *= g; if (! mono) x[1][i] *= g;
        }
        // previo a valvulas
        if (s.tube > 0.5f || st.tube.wet.moving() || st.tube.wet.v > 0) st.tube.process (x, mono, n, st.tmp);
        // bits / rate
        if (s.bits > 0 || s.srate > 0)
        {
            if (mono) { FloatVectorOperations::copy (x[1], x[0], n); mono = false; }
            st.crush.process (x, n);
        }
        // canal "fat": HPF, EQ parametrico, puerta / compresor / limitador
        if (s.hpf > 19) st.hpf.process (x, mono ? 1 : 2, n);
        if (s.dEq) for (auto& b : st.peq) b.process (x, mono ? 1 : 2, n);
        if (st.fat.active())
        {
            if (mono) { FloatVectorOperations::copy (x[1], x[0], n); mono = false; }
            st.fat.process (x[0], x[1], n);
            gateOpen[c] = st.fat.meterOpen.load();
        }
        // inserts RT
        for (auto& nd : st.ins) nd->process (x, mono, n);
        // EQ de la consola + color
        if (st.eqActive() || st.lf.g.moving() || st.mid.g.moving() || st.hf.g.moving())
        {
            const int nch = mono ? 1 : 2;
            st.lf.process (x, nch, n); st.lfRes.process (x, nch, n); st.lfDip.process (x, nch, n);
            st.mid.process (x, nch, n); st.hf.process (x, nch, n); st.hfRes.process (x, nch, n);
            st.drive.process (x, nch, n, st.tmp);
        }
        // filtro paso bajo
        if (s.lpf < 19990) st.lpf.process (x, mono ? 1 : 2, n);
        // phaser: 4 pasa todo con LFO
        if (s.ph > 0.5f || st.phWet.moving())
        {
            const int nch = mono ? 1 : 2;
            for (int s0 = 0; s0 < n; s0 += 8)
            {
                const int m = jmin (8, n - s0);
                float l = 0; for (int i = 0; i < m; ++i) l = st.phLfo.next();
                for (auto& a : st.phAp) a.set (BQ::allpass, 900.0f + l * 700.0f, 0.6f, 0);
                for (int i = s0; i < s0 + m; ++i)
                {
                    const float wg = st.phWet.next(), dg = st.phDry.next();
                    for (int ch = 0; ch < nch; ++ch)
                    {
                        float v = x[ch][i];
                        for (auto& a : st.phAp) v = a.tick (v, ch);
                        x[ch][i] = dg * x[ch][i] + wg * v;
                    }
                }
            }
        }
        // flanger: retardo modulado con realimentacion
        if (s.fl > 0.5f || st.flWet.moving())
        {
            for (int i = 0; i < n; ++i)
            {
                const double d = (0.004 + st.flLfo.next() * 0.0028) * sr;
                const float wg = st.flWet.next(), dg = st.flDry.next();
                const float y0 = st.flDl.read (0, d), y1 = st.flDl.read (1, d);
                const float in0 = x[0][i], in1 = mono ? in0 : x[1][i];
                st.flDl.write (in0 + 0.55f * st.flFb.swap (0, y0), in1 + 0.55f * st.flFb.swap (1, y1));
                st.flDl.advance(); st.flFb.advance();
                x[0][i] = dg * in0 + wg * y0;
                if (! mono) x[1][i] = dg * in1 + wg * y1;
            }
        }
        if (s.fb > 0.001f && ! mono) fbMono = false;
        if (mono) FloatVectorOperations::copy (x[1], x[0], n);
        // ---- post: medidor de entrada (OL), PFL y envio FOLDBACK (pre-fader)
        chPre[c].put (peakOf (x[0], n), 0);
        float* pf[2] = { pflBus.getWritePointer (0), pflBus.getWritePointer (1) };
        float* fbb[2] = { fbBus.getWritePointer (0), fbBus.getWritePointer (1) };
        float* ef[2] = { efxBus.getWritePointer (0), efxBus.getWritePointer (1) };
        float* db[2] = { dubIn.getWritePointer (0), dubIn.getWritePointer (1) };
        float pk = 0; double sum = 0;
        for (int i = 0; i < n; ++i)
        {
            const float pg = st.pfl.next(), fg = st.fbSend.next();
            const float l = x[0][i], r = x[1][i];
            pf[0][i] += l * pg; pf[1][i] += r * pg;
            fbb[0][i] += l * fg; fbb[1][i] += r * fg;
            const float g = st.fader.next() * st.mute.next();
            const float yl = l * g, yr = r * g;
            x[0][i] = yl; x[1][i] = yr;
            pk = jmax (pk, std::abs (yl), std::abs (yr)); sum += yl * yl;
            const float eg = st.efxSend.next(), dg = st.dubSend.next();
            ef[0][i] += yl * eg; ef[1][i] += yr * eg;
            db[0][i] += yl * dg; db[1][i] += yr * dg;
        }
        chPost[c].put (pk, (float) std::sqrt (sum / n));
        tapMono (100 + c, x[0], mono ? nullptr : x[1]);
        // ---- paneo y asignacion a buses
        float* p[2] = { st.panned.getWritePointer (0), st.panned.getWritePointer (1) };
        st.pan.process (x[0], x[1], mono, p[0], p[1], n);
        float* b12[2] = { bus12.getWritePointer (0), bus12.getWritePointer (1) };
        float* b34[2] = { bus34.getWritePointer (0), bus34.getWritePointer (1) };
        float* lr[2] = { stereoIn.getWritePointer (0), stereoIn.getWritePointer (1) };
        for (int i = 0; i < n; ++i)
        {
            const float a = st.to12.next(), b = st.to34.next(), cc = st.toLR.next();
            b12[0][i] += p[0][i] * a; b12[1][i] += p[1][i] * a;
            b34[0][i] += p[0][i] * b; b34[1][i] += p[1][i] * b;
            lr[0][i] += p[0][i] * cc; lr[1][i] += p[1][i] * cc;
        }
    }

    float* lr[2] = { stereoIn.getWritePointer (0), stereoIn.getWritePointer (1) };
    if (snapping) { Smooth::snap = false; snapNext = false; }
    // ---- grupos 1-4 (mono) con fader, medidor y paneo
    for (int g = 0; g < 4; ++g)
    {
        const float* src = (g < 2 ? bus12 : bus34).getReadPointer (g % 2);
        float* gb = grpTmp.getWritePointer (0);
        float* gb2 = grpTmp.getWritePointer (1);
        FloatVectorOperations::copy (gb, src, n);
        // procesado del grupo (filtros, EQ, compresor, inserts): solo si se usa (el grupo de Retracker es limpio)
        auto& D = grp[g]; const auto& G = masterLive.groups[g];
        bool gm = true;
        float* gp[2] = { gb, gb2 };
        if (G.hpf > 20.5f) D.hp.process (gp, 1, n);
        if (std::abs (G.lf) > 0.05f || D.lf.g.moving()) D.lf.process (gp, 1, n);
        if (std::abs (G.mid) > 0.05f || D.mid.g.moving()) D.mid.process (gp, 1, n);
        if (std::abs (G.hf) > 0.05f || D.hf.g.moving()) D.hf.process (gp, 1, n);
        if (G.lpf < 19990) D.lp.process (gp, 1, n);
        if (G.cOn) { FloatVectorOperations::copy (gb2, gb, n); D.comp.process (gb, gb2, n); gm = false; }
        for (auto& nd : D.ins) nd->process (gp, gm, n);
        if (gm) FloatVectorOperations::copy (gb2, gb, n);
        for (int i = 0; i < n; ++i) { const float fg = grpFader[g].next(); gb[i] *= fg; gb2[i] *= fg; }
        groups[g].put (jmax (peakOf (gb, n), gm ? 0.0f : peakOf (gb2, n)), rmsOf (gb, n));
        tapMono (2 + g, gb, gm ? nullptr : gb2);
        float* pl = tmp.getWritePointer (0); float* pr = tmp.getWritePointer (1);
        grpPan[g].process (gb, gb2, gm, pl, pr, n);
        FloatVectorOperations::add (lr[0], pl, n); FloatVectorOperations::add (lr[1], pr, n);
    }
    // ---- retorno 1: reverb
    float* e[2] = { efxBus.getWritePointer (0), efxBus.getWritePointer (1) };
    for (int i = 0; i < n; ++i) { const float g = efxM.next(); e[0][i] *= g; e[1][i] *= g; }   // efxBus ahora = salida de EFFECT master
    {
        float* t[2] = { tmp.getWritePointer (0), tmp.getWritePointer (1) };
        FloatVectorOperations::copy (t[0], e[0], n); FloatVectorOperations::copy (t[1], e[1], n);
        reverb.process (t, n);
        for (int i = 0; i < n; ++i) { const float g = ret1.next(); t[0][i] *= g; t[1][i] *= g; }
        float* o[2] = { tmp2.getWritePointer (0), tmp2.getWritePointer (1) };
        ret1Pan.process (t[0], t[1], false, o[0], o[1], n);
        FloatVectorOperations::add (lr[0], o[0], n); FloatVectorOperations::add (lr[1], o[1], n);
    }
    // ---- retorno 2: eco a tempo (foldback)
    float* f[2] = { fbBus.getWritePointer (0), fbBus.getWritePointer (1) };
    for (int i = 0; i < n; ++i) { const float g = fbM.next(); f[0][i] *= g; f[1][i] *= g; }
    {
        const double d = jmin (3.9, 60.0 / bpmNow * 0.75) * sr;
        float* t[2] = { tmp.getWritePointer (0), tmp.getWritePointer (1) };
        for (int i = 0; i < n; ++i)
        {
            const float y0 = echoLp.tick (echo.read (0, d), 0), y1 = echoLp.tick (echo.read (1, d), 1);
            echo.write (f[0][i] + 0.35f * echoFb.swap (0, y0), f[1][i] + 0.35f * echoFb.swap (1, y1));
            echo.advance(); echoFb.advance();
            const float g = ret2.next();
            t[0][i] = y0 * g; t[1][i] = y1 * g;
        }
        float* o[2] = { tmp2.getWritePointer (0), tmp2.getWritePointer (1) };
        ret2Pan.process (t[0], t[1], fbMono, o[0], o[1], n);
        FloatVectorOperations::add (lr[0], o[0], n); FloatVectorOperations::add (lr[1], o[1], n);
    }
    // ---- DUB FX
    {
        auto& d = *dubFx;
        // comandos de la interfaz (sirenas, golpes)
        {
            int s1, n1, s2, n2;
            const int ready = d.cmdFifo.getNumReady();
            d.cmdFifo.prepareToRead (ready, s1, n1, s2, n2);
            auto run = [&] (int start, int cnt) {
                for (int k = 0; k < cnt; ++k)
                {
                    auto& cm = d.cmds[start + k];
                    if (cm.type == 0)
                    {
                        Voice* v = nullptr;
                        for (auto& vv : d.voices) if (! vv.active) { v = &vv; break; }
                        if (v == nullptr) continue;
                        *v = Voice();
                        v->active = true; v->id = cm.id; v->kind = String::fromUTF8 (cm.kind);
                        v->k = std::pow (2.0, d.pitch / 12.0); v->rateMul = d.rate; v->depthMul = d.depth;
                        v->filt.prepare (sr);
                        v->rnd.setSeed ((int64) cm.id * 7919);
                        const auto kd = v->kind;
                        if (kd == "laser") v->len = 0.7;
                        else if (kd == "horn") { v->len = 1.0; v->filt.set (BQ::lowpass, 3200, 1, 0); }
                        else if (kd == "shot") { v->len = 0.4; v->filt.set (BQ::bandpass, (float) (1400 * v->k), 0.9f, 0); }
                        else if (kd == "snare") { v->len = 0.35; v->filt.set (BQ::bandpass, (float) (2200 * v->k), 0.9f, 0); }
                        else if (kd == "thunder") { v->len = 2.5; v->filt.set (BQ::lowpass, (float) (400 * v->k), 0.5f, 0); }
                        else if (kd == "drop") v->len = 1.3;
                        else v->baseF = Voice::siren (kd).f * v->k;
                    }
                    else
                        for (auto& vv : d.voices) if (vv.active && vv.id == cm.id && vv.stopAt < 0) vv.stopAt = jmax (vv.t, 0.03);
                }
            };
            run (s1, n1); run (s2, n2);
            d.cmdFifo.finishedRead (n1 + n2);
        }
        float* sir = d.sir.getWritePointer (0);
        FloatVectorOperations::clear (sir, n);
        bool anyVoice = false;
        for (auto& v : d.voices)
            if (v.active)
            {
                anyVoice = true;
                for (int i = 0; i < n && v.active; ++i) sir[i] += v.next (sr);
            }
        for (int i = 0; i < n; ++i) sir[i] *= d.sirenGain.next();
        float* in[2] = { d.in.getWritePointer (0), d.in.getWritePointer (1) };
        FloatVectorOperations::copy (in[0], dubIn.getReadPointer (0), n);
        FloatVectorOperations::copy (in[1], dubIn.getReadPointer (1), n);
        FloatVectorOperations::add (in[0], sir, n); FloatVectorOperations::add (in[1], sir, n);
        d.hp.process (in, 2, n);
        float* w[2] = { d.wet.getWritePointer (0), d.wet.getWritePointer (1) };
        for (int s0 = 0; s0 < n; s0 += 16)
        {
            const int m = jmin (16, n - s0);
            d.lp.bq.set (BQ::lowpass, d.lp.f.advance (m), d.lp.q.advance (m), 0);
            for (int i = s0; i < s0 + m; ++i)
            {
                const double dt = d.dlTime.next();
                const float y0 = d.lp.bq.tick (d.dl.read (0, dt), 0), y1 = d.lp.bq.tick (d.dl.read (1, dt), 1);
                const float fg = d.fb.next();
                d.dl.write (in[0][i] + d.cyc.swap (0, fg * d.sat.shape (y0)), in[1][i] + d.cyc.swap (1, fg * d.sat.shape (y1)));
                d.dl.advance(); d.cyc.advance();
                w[0][i] = y0; w[1][i] = y1;
            }
        }
        float* sp[2] = { d.sp.getWritePointer (0), d.sp.getWritePointer (1) };
        for (int i = 0; i < n; ++i) { const float g = d.springIn.next(); sp[0][i] = w[0][i] * g; sp[1][i] = w[1][i] * g; }
        d.spring.process (sp, n);
        float* ch[2] = { d.chan.getWritePointer (0), d.chan.getWritePointer (1) };
        for (int i = 0; i < n; ++i)
        {
            const float g = d.ret.next();
            ch[0][i] = (w[0][i] + sp[0][i] + sir[i]) * g;
            ch[1][i] = (w[1][i] + sp[1][i] + sir[i]) * g;
        }
        d.cLf.process (ch, 2, n); d.cHf.process (ch, 2, n); d.cLp.process (ch, 2, n);
        for (int i = 0; i < n; ++i) { const float g = d.cFader.next() * d.cMute.next(); ch[0][i] *= g; ch[1][i] *= g; }
        float* o[2] = { tmp2.getWritePointer (0), tmp2.getWritePointer (1) };
        d.cPan.process (ch[0], ch[1], false, o[0], o[1], n);
        dub.put (jmax (peakOf (o[0], n), peakOf (o[1], n)), 0);
        tapMono (6, o[0], o[1]);
        FloatVectorOperations::add (lr[0], o[0], n); FloatVectorOperations::add (lr[1], o[1], n);
        ignoreUnused (anyVoice);
    }
    // ---- master: inserts, suma analogica, maquina, fader
    {
        bool mono = false;
        if (masterLive.matchOn || matchG.moving())
        {
            for (auto& b : matchBq) b.process (lr, 2, n);
            for (int i = 0; i < n; ++i) { const float g = matchG.next(); lr[0][i] *= g; lr[1][i] *= g; }
        }
        if (masterInsOn.load()) for (auto& nd : masterIns) nd->process (lr, mono, n);
        analog.process (lr, mono, n, tmp);
        machine.process (lr[0], lr[1], n);
        for (int i = 0; i < n; ++i) { const float g = masterGain.next(); lr[0][i] *= g; lr[1][i] *= g; }
        masterL.put (peakOf (lr[0], n), rmsOf (lr[0], n));
        masterR.put (peakOf (lr[1], n), rmsOf (lr[1], n));
        tapMono (0, lr[0], nullptr);
        tapMono (1, lr[1], nullptr);
    }
    // ---- seleccion de monitor
    const auto& mon = masterLive.mon;
    monSt.set (! anyPfl && mon == "stereo" ? 1.0f : 0.0f);
    monEfx.set (! anyPfl && mon == "effect" ? 1.0f : 0.0f);
    monFb.set (! anyPfl && mon == "foldback" ? 1.0f : 0.0f);
    monPfl.set (anyPfl ? 1.0f : 0.0f);
    const float* pf[2] = { pflBus.getReadPointer (0), pflBus.getReadPointer (1) };
    for (int i = 0; i < n; ++i)
    {
        const float a = monSt.next(), b = monEfx.next(), c = monFb.next(), d = monPfl.next() * soloLvl.next();
        outL[i] = a * lr[0][i] + b * e[0][i] + c * f[0][i] + d * pf[0][i];
        outR[i] = a * lr[1][i] + b * e[1][i] + c * f[1][i] + d * pf[1][i];
    }
    if (tapeM != nullptr)
    {
        const float* tp[TapeMachine::numTracks];
        for (int k = 0; k < TapeMachine::numTracks; ++k) tp[k] = taps ? tapBuf.getReadPointer (k) : nullptr;
        tapeM->process (tp, n, outL, outR);
    }
}
}
