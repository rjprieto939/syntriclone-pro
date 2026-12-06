#include "fx/rtconsole/RtNative.h"

namespace syntri::rtc
{
using namespace juce;

const std::vector<NativeDef>& nativeDefs()
{
    static const std::vector<NativeDef> defs = {
        { "comp", "RT Comp · compresor de precision", "dyn", { { "thr", -50, 0, -18, "dB", false, {} }, { "ratio", 1, 20, 4, ":1", false, {} }, { "knee", 0, 24, 6, "dB", false, {} },
            { "att", 0.05f, 100, 10, "ms", true, {} }, { "rel", 10, 2000, 160, "ms", true, {} }, { "sc", 0, 300, 0, "Hz", false, {} }, { "makeup", 0, 24, 4, "dB", false, {} }, { "mix", 0, 100, 100, "%", false, {} } } },
        { "gate", "RT Gate · puerta de ruido", "dyn", { { "thr", -80, 0, -45, "dB", false, {} }, { "range", -80, 0, -60, "dB", false, {} }, { "att", 0.05f, 20, 0.5f, "ms", true, {} },
            { "hold", 0, 500, 40, "ms", false, {} }, { "rel", 5, 2000, 150, "ms", true, {} }, { "key", 0, 500, 0, "Hz", false, {} } } },
        { "eq", "RT EQ", "eq", { { "lowF", 30, 400, 90, "Hz", true, {} }, { "low", -15, 15, 0, "dB", false, {} }, { "midF", 200, 6000, 1200, "Hz", true, {} }, { "mid", -15, 15, 0, "dB", false, {} },
            { "q", 0.3f, 6, 1, "", true, {} }, { "highF", 2000, 16000, 9000, "Hz", true, {} }, { "high", -15, 15, 0, "dB", false, {} } } },
        { "reverb", "RT Reverb", "space", { { "size", 0.2f, 6, 2.2f, "s", true, {} }, { "damp", 1000, 16000, 6000, "Hz", true, {} }, { "pre", 0, 120, 15, "ms", false, {} }, { "mix", 0, 100, 25, "%", false, {} } } },
        { "echo", "RT Echo", "space", { { "beats", 0.125f, 2, 0.75f, "beat", true, {} }, { "fb", 0, 95, 45, "%", false, {} }, { "tone", 500, 12000, 3500, "Hz", true, {} }, { "mix", 0, 100, 30, "%", false, {} } } },
        { "flanger", "RT Flanger", "mod", { { "rate", 0.03f, 5, 0.25f, "Hz", true, {} }, { "depth", 0, 100, 60, "%", false, {} }, { "fb", 0, 90, 55, "%", false, {} }, { "mix", 0, 100, 50, "%", false, {} } } },
        { "phaser", "RT Phaser", "mod", { { "rate", 0.03f, 8, 0.4f, "Hz", true, {} }, { "depth", 0, 100, 70, "%", false, {} }, { "fb", 0, 85, 40, "%", false, {} }, { "mix", 0, 100, 50, "%", false, {} } } },
        { "chorus", "RT Chorus", "mod", { { "rate", 0.05f, 5, 0.6f, "Hz", true, {} }, { "depth", 0, 100, 45, "%", false, {} }, { "mix", 0, 100, 40, "%", false, {} } } },
        { "sat", "RT Saturator", "sat", { { "drive", 0, 24, 6, "dB", false, {} }, { "tone", 1000, 18000, 9000, "Hz", true, {} }, { "mix", 0, 100, 100, "%", false, {} } } },
        { "fet76", "RT FET-76 · compresor FET", "dyn", { { "input", 0, 36, 12, "dB", false, {} }, { "output", -24, 12, -6, "dB", false, {} }, { "attack", 0.02f, 0.8f, 0.2f, "ms", true, {} },
            { "release", 50, 1000, 300, "ms", true, {} }, { "ratio", 4, 24, 4, ":1", false, {} }, { "mix", 0, 100, 100, "%", false, {} } } },
        { "opto2a", "RT Opto-2A · optico", "dyn", { { "peak", 0, 100, 40, "", false, {} }, { "gain", 0, 30, 6, "dB", false, {} }, { "mode", 0, 1, 0, "", false, {} }, { "mix", 0, 100, 100, "%", false, {} } } },
        { "busvca", "RT Bus VCA · bus de mezcla", "dyn", { { "thr", -30, 0, -12, "dB", false, {} }, { "ratio", 2, 10, 4, ":1", false, {} }, { "attack", 0.1f, 30, 3, "ms", true, {} },
            { "release", 100, 1000, 300, "ms", true, {} }, { "makeup", 0, 15, 3, "dB", false, {} }, { "mix", 0, 100, 100, "%", false, {} } } },
        { "varimu", "RT Vari-Mu · valvulas", "dyn", { { "thr", -40, 0, -16, "dB", false, {} }, { "ratio", 1.5f, 6, 2.5f, ":1", false, {} }, { "attack", 0.2f, 80, 20, "ms", true, {} },
            { "release", 100, 1000, 600, "ms", true, {} }, { "tube", 0, 100, 40, "", false, {} }, { "makeup", 0, 15, 3, "dB", false, {} } } },
        { "strip737", "RT Class-A 737 · previo + optico + EQ", "dyn", { { "drive", 0, 100, 35, "", false, {} }, { "hpf", 20, 300, 30, "Hz", true, {} }, { "comp", 0, 100, 30, "", false, {} },
            { "lowF", 32, 150, 80, "Hz", true, {} }, { "low", -10, 10, 0, "dB", false, {} }, { "midF", 150, 16000, 2500, "Hz", true, {} }, { "mid", -12, 12, 0, "dB", false, {} },
            { "air", 10000, 20000, 15000, "Hz", true, {} }, { "high", -10, 12, 0, "dB", false, {} }, { "out", -12, 12, 0, "dB", false, {} } } },
        { "clarity", "RT Parallel Clarity · EQ paralelo de agudos", "eq", { { "focus", 0, 10, 0, "", false, {} }, { "fband", 0, 2, 1, "", false, { "OUT", "LIFT 800", "OPEN 3k" } },
            { "fshape", 0, 1, 1, "", false, { "TIGHT", "DIFFUSE" } }, { "clarity", 0, 10, 0, "", false, {} },
            { "cband", 0, 4, 2, "", false, { "OUT", "PRESENCE 5k", "SHEEN 9k", "SHIMMER 19k", "SILK 39k" } }, { "ff", 0, 1, 1, "", false, { "FF MUTE", "FF ON" } },
            { "mode", 0, 2, 0, "", false, { "STEREO", "MID", "SIDE" } }, { "out", -12, 12, 0, "dB", false, {} } } },
    };
    return defs;
}

const NativeDef* nativeDef (const String& id)
{
    for (auto& d : nativeDefs()) if (id == d.id) return &d;
    return nullptr;
}

float InsertItem::get (const String& k) const
{
    if (auto it = p.find (k); it != p.end()) return it->second;
    if (auto* d = nativeDef (native))
        for (auto& pd : d->params) if (k == pd.key) return pd.def;
    return 0.0f;
}

var InsertItem::toVar() const
{
    auto* o = new DynamicObject();
    if (native.isNotEmpty()) o->setProperty ("native", native);
    if (pluginId.isNotEmpty()) o->setProperty ("plugin_id", pluginId);
    if (name.isNotEmpty()) o->setProperty ("name", name);
    o->setProperty ("bypass", bypass);
    auto* pp = new DynamicObject();
    for (auto& [k, v] : p) pp->setProperty (k, v);
    o->setProperty ("p", var (pp));
    return var (o);
}

InsertItem InsertItem::fromVar (const var& v)
{
    InsertItem it;
    it.native = v["native"].toString();
    it.pluginId = v["plugin_id"].toString();
    it.name = v["name"].toString();
    it.bypass = (bool) v["bypass"];
    if (auto* o = v["p"].getDynamicObject())
        for (auto& pr : o->getProperties()) it.p[pr.name.toString()] = (float) (double) pr.value;
    return it;
}

// ---------------------------------------------------------------------------------------------
NativeNode::NativeNode (String type) : kind (std::move (type))
{
    if (auto* d = nativeDef (kind))
        for (auto& pd : d->params) par[pd.key] = pd.def;
    live = par;
}

float NativeNode::q (const char* k) const
{
    if (auto it = live.find (k); it != live.end()) return it->second;
    return 0.0f;
}

bool NativeNode::makesStereo() const
{
    static const StringArray st { "comp", "gate", "fet76", "opto2a", "busvca", "varimu", "strip737", "reverb", "clarity" };
    return st.contains (kind);
}

float NativeNode::gainReduction() const { return jmax (-30.0f, dyn.meterGr.load()); }

namespace
{
    void onePoleHP (double& b0, double& b1, double& a1, double fs, double fc)
    {
        const double wc = 2 * kPi * fc, fm = jmin (fc, 0.3 * fs), wm = 2 * kPi * fm, K = wm / std::tan (wm / (2 * fs)), d = K + wc;
        b0 = K / d; b1 = -K / d; a1 = (wc - K) / d;
    }
    void onePoleLP (double& b0, double& b1, double& a1, double fs, double fc)
    {
        const double wc = 2 * kPi * fc, wm = 2 * kPi * jmin (fc, 0.3 * fs), K = wm / std::tan (wm / (2 * fs)), d = K + wc;
        b0 = wc / d; b1 = wc / d; a1 = (wc - K) / d;
    }
}

void NativeNode::prepare (double s, int blk, double b)
{
    sr = s; block = blk; bpm = b;
    tmp.setSize (2, blk); tmp2.setSize (2, blk);
    dyn.prepare (s);
    for (auto* sm : { &wet, &dry, &gIn, &gOut }) sm->prepare (s, 0.02);
    wet.jump (0); dry.jump (1); gIn.jump (1); gOut.jump (1);
    if (kind == "eq")
    {
        b1.prepare (s, BQ::lowshelf, 90); b2.prepare (s, BQ::peaking, 1200); b3.prepare (s, BQ::highshelf, 9000);
    }
    else if (kind == "reverb")
    {
        dl.prepare (s, 0.2, false);
        conv.prepare (s, blk);
        b1.prepare (s, BQ::lowpass, 6000, 1.0f);
        irSize = -1;
    }
    else if (kind == "echo")
    {
        dl.prepare (s, 4.0, true);
        b1.prepare (s, BQ::lowpass, 3500, 1.0f);
    }
    else if (kind == "flanger" || kind == "chorus")
    {
        dl.prepare (s, 0.1, kind == "flanger");
        lfo.prepare (s, 440);
    }
    else if (kind == "phaser")
    {
        lfo.prepare (s, 440);
        for (auto& a : ap) a.prepare (s);
        for (auto& f : phFb) f.assign ((size_t) kQuantum, 0.0f);
        phW = 0;
    }
    else if (kind == "opto2a" || kind == "varimu")
    {
        tube.prepare (s, blk, false);
        b1.prepare (s, BQ::highshelf, 6000, 1, 0.8f);
    }
    else if (kind == "strip737")
    {
        tube.prepare (s, blk, false);
        b1.prepare (s, BQ::highpass, 30, 0.7f);
        b2.prepare (s, BQ::lowshelf, 80); b3.prepare (s, BQ::peaking, 2500, 0.9f); b4.prepare (s, BQ::highshelf, 15000);
    }
    else if (kind == "sat")
    {
        ws.prepare (s, blk);
        ws.curve.resize (2048);
        for (int i = 0; i < 2048; ++i) { const double x = i / 1023.5 - 1; ws.curve[(size_t) i] = (float) (std::tanh (x * 1.5 + 0.12 * x * x) / std::tanh (1.5)); }
        ws.os2 = true;
        b1.prepare (s, BQ::lowpass, 9000, 1.0f);
    }
    else if (kind == "clarity")
    {
        for (int b = 0; b < 2; ++b)
            for (int sh = 0; sh < 2; ++sh)
            {
                onePoleHP (focus[b][sh][0].b0, focus[b][sh][0].b1, focus[b][sh][0].a1, s, b == 0 ? 800 : 3000);
                onePoleLP (focus[b][sh][1].b0, focus[b][sh][1].b1, focus[b][sh][1].a1, s, 14000);
                focusG[b][sh].prepare (s, 0.02); focusG[b][sh].jump (0);
            }
        const double cf[4] = { 5000, 9000, 19000, 39000 };
        for (int i = 0; i < 4; ++i) { onePoleHP (clar[i].b0, clar[i].b1, clar[i].a1, s, cf[i]); clarG[i].prepare (s, 0.02); clarG[i].jump (0); }
        for (auto* sm : { &ffG, &selSt, &selMid, &selSide, &wSt, &wSide }) sm->prepare (s, 0.02);
        ffG.jump (1); selSt.jump (1); selMid.jump (0); selSide.jump (0); wSt.jump (1); wSide.jump (0);
    }
    setParams (par);
    pull();
}

void NativeNode::setParams (const std::map<String, float>& p)
{
    {
        const SpinLock::ScopedLockType sl (parLock);
        for (auto& [k, v] : p) par[k] = v;
    }
    if (kind == "reverb")
    {
        const float sz = par.count ("size") ? par["size"] : 2.2f;
        if (std::abs (sz - irSize) > 0.05f)
        {
            irSize = sz;
            conv.load (noiseImpulse (sr, sz, 2.6, 7771 + (int64) (sz * 100)), sr);
        }
    }
}

void NativeNode::pull()
{
    const SpinLock::ScopedTryLockType sl (parLock);
    if (sl.isLocked()) live = par;
}

void NativeNode::process (float* const* ch, bool& mono, int n)
{
    pull();
    const int nch = mono ? 1 : 2;
    float* t[2] = { tmp.getWritePointer (0), tmp.getWritePointer (1) };
    auto mixDryWet = [&] {
        for (int i = 0; i < n; ++i)
        {
            const float wg = wet.next(), dg = dry.next();
            for (int c = 0; c < nch; ++c) ch[c][i] = dg * ch[c][i] + wg * t[c][i];
        }
    };
    auto toStereo = [&] { if (mono) { FloatVectorOperations::copy (ch[1], ch[0], n); mono = false; } };

    if (kind == "comp" || kind == "gate" || kind == "busvca")
    {
        toStereo();
        if (kind == "comp")
            dyn.p = { false, q ("thr"), q ("ratio"), q ("knee"), q ("att"), q ("rel"), 0, true, q ("sc"), q ("mix") / 100.0f, q ("makeup"), 0, -60, 40, 4, 0 };
        else if (kind == "gate")
            dyn.p = { true, q ("thr"), 4, 6, q ("att"), q ("rel"), 0, false, q ("key"), 1, 0, 0, q ("range"), q ("hold"), 4, 0 };
        else
            dyn.p = { false, q ("thr"), q ("ratio"), 3, q ("attack"), q ("release"), 0, true, 90, q ("mix") / 100.0f, q ("makeup"), 0, -60, 40, 4, 0 };
        dyn.process (ch[0], ch[1], n);
        return;
    }
    if (kind == "fet76")
    {
        toStereo();
        const bool all = q ("ratio") > 20;
        gIn.set (dbToGain (q ("input"))); gOut.set (dbToGain (q ("output")));
        dyn.p = { false, all ? -30.0f : -24.0f, all ? 30.0f : q ("ratio"), all ? 0.0f : 3.0f, jmax (0.02f, q ("attack")), q ("release"), all ? q ("release") * 2.5f : 0.0f,
                  false, 0, q ("mix") / 100.0f, 0, all ? 55.0f : 22.0f, -60, 40, 4, 0 };
        Smooth gi = gIn;
        for (int c = 0; c < 2; ++c) { Smooth g = gi; for (int i = 0; i < n; ++i) ch[c][i] *= g.next(); if (c == 1) gIn = g; }
        dyn.process (ch[0], ch[1], n);
        Smooth go = gOut;
        for (int c = 0; c < 2; ++c) { Smooth g = go; for (int i = 0; i < n; ++i) ch[c][i] *= g.next(); if (c == 1) gOut = g; }
        return;
    }
    if (kind == "opto2a")
    {
        toStereo();
        const bool lim = q ("mode") >= 0.5f;
        dyn.p = { false, -q ("peak") * 0.4f, lim ? 10.0f : 3.0f, lim ? 6.0f : 12.0f, 10, 60, 1500, true, 0, q ("mix") / 100.0f, q ("gain"), 0, -60, 40, 4, 0 };
        dyn.process (ch[0], ch[1], n);
        tube.set (18);
        tube.process (ch, mono, n, tmp2);
        b1.process (ch, 2, n);
        return;
    }
    if (kind == "varimu")
    {
        toStereo();
        dyn.p = { false, q ("thr"), q ("ratio"), 24, q ("attack"), q ("release"), q ("release") * 2, true, 0, 1, q ("makeup"), 0, -60, 40, 4, 0 };
        dyn.process (ch[0], ch[1], n);
        tube.set (q ("tube"));
        tube.process (ch, mono, n, tmp2);
        return;
    }
    if (kind == "strip737")
    {
        tube.set (q ("drive"));
        tube.process (ch, mono, n, tmp2);
        b1.setTargets (q ("hpf"), 0.7f, 0);
        b1.process (ch, nch, n);
        toStereo();
        dyn.p = { false, -q ("comp") * 0.35f, 3, 10, 12, 80, 1200, true, 0, 1, q ("comp") * 0.06f, 0, -60, 40, 4, 0 };
        dyn.process (ch[0], ch[1], n);
        b2.setTargets (q ("lowF"), 1, q ("low")); b3.setTargets (q ("midF"), 0.9f, q ("mid"));
        b4.setTargets (jmin (q ("air"), (float) (sr * 0.45)), 1, q ("high"));
        b2.process (ch, 2, n); b3.process (ch, 2, n); b4.process (ch, 2, n);
        gOut.set (dbToGain (q ("out")));
        for (int i = 0; i < n; ++i) { const float g = gOut.next(); ch[0][i] *= g; ch[1][i] *= g; }
        return;
    }
    if (kind == "eq")
    {
        b1.setTargets (q ("lowF"), 1, q ("low")); b2.setTargets (q ("midF"), q ("q"), q ("mid")); b3.setTargets (q ("highF"), 1, q ("high"));
        b1.process (ch, nch, n); b2.process (ch, nch, n); b3.process (ch, nch, n);
        return;
    }
    if (kind == "reverb")
    {
        const double preS = q ("pre") / 1000.0 * sr;
        for (int i = 0; i < n; ++i)
        {
            dl.write (ch[0][i], ch[nch - 1][i]);
            t[0][i] = dl.read (0, preS); t[1][i] = dl.read (1, preS);
            dl.advance();
        }
        conv.process (t, n);
        b1.setTargets (q ("damp"), 1, 0);
        b1.process (t, 2, n);
        wet.set (q ("mix") / 100.0f * 1.4f); dry.set (1 - q ("mix") / 100.0f * 0.5f);
        toStereo();
        for (int i = 0; i < n; ++i) { const float wg = wet.next(), dg = dry.next(); ch[0][i] = dg * ch[0][i] + wg * t[0][i]; ch[1][i] = dg * ch[1][i] + wg * t[1][i]; }
        return;
    }
    if (kind == "echo")
    {
        const double d = jmin (3.9, q ("beats") * 60.0 / jmax (1.0, bpm)) * sr;
        const float fb = q ("fb") / 100.0f;
        b1.setTargets (q ("tone"), 1, 0);
        for (int s = 0; s < n; s += 16)
        {
            const int m = jmin (16, n - s);
            b1.bq.set (BQ::lowpass, b1.f.advance (m), 1, 0);
            for (int i = s; i < s + m; ++i)
            {
                const float y0 = b1.bq.tick (dl.read (0, d), 0), y1 = b1.bq.tick (dl.read (1, d), 1);
                dl.write (ch[0][i] + fb * cyc.swap (0, y0), ch[nch - 1][i] + fb * cyc.swap (1, y1));
                dl.advance(); cyc.advance();
                t[0][i] = y0; t[1][i] = y1;
            }
        }
        wet.set (q ("mix") / 100.0f); dry.set (1 - q ("mix") / 200.0f);
        mixDryWet();
        return;
    }
    if (kind == "flanger" || kind == "chorus")
    {
        const bool fl = kind == "flanger";
        const float base = fl ? 0.003f : 0.018f, dep = (fl ? 0.0028f : 0.009f) * q ("depth") / 100.0f, fb = fl ? q ("fb") / 100.0f : 0.0f;
        lfo.freq.set (q ("rate"));
        for (int i = 0; i < n; ++i)
        {
            const double d = (base + lfo.next() * dep) * sr;
            const float y0 = dl.read (0, d), y1 = dl.read (1, d);
            dl.write (ch[0][i] + fb * cyc.swap (0, y0), ch[nch - 1][i] + fb * cyc.swap (1, y1));
            dl.advance(); cyc.advance();
            t[0][i] = y0; t[1][i] = y1;
        }
        wet.set (q ("mix") / 100.0f * 0.9f); dry.set (1 - q ("mix") / 250.0f);
        mixDryWet();
        return;
    }
    if (kind == "phaser")
    {
        lfo.freq.set (q ("rate"));
        const float dep = 900.0f * q ("depth") / 100.0f, fb = q ("fb") / 100.0f * 0.8f;
        for (int c = 0; c < nch; ++c) FloatVectorOperations::copy (t[c], ch[c], n);
        for (int s = 0; s < n; s += 8)
        {
            const int m = jmin (8, n - s);
            float l = 0; for (int i = 0; i < m; ++i) l = lfo.next();
            for (int k = 0; k < 6; ++k) ap[k].set (BQ::allpass, 600.0f + k * 250.0f + l * dep, 0.5f, 0);
            for (int i = s; i < s + m; ++i)
                for (int c = 0; c < nch; ++c)
                {
                    // la realimentacion vuelve a la primera etapa con un bloque de render de retraso (como en Web Audio)
                    float x = t[c][i] + fb * phFb[c][(size_t) phW];
                    for (int k = 0; k < 6; ++k) x = ap[k].tick (x, c);
                    phFb[c][(size_t) phW] = x;
                    t[c][i] = x;
                    if (c == nch - 1) phW = (phW + 1) % kQuantum;
                }
        }
        wet.set (q ("mix") / 100.0f); dry.set (1 - q ("mix") / 200.0f);
        mixDryWet();
        return;
    }
    if (kind == "sat")
    {
        gIn.set (dbToGain (q ("drive"))); gOut.set (dbToGain (-q ("drive") * 0.6f));
        for (int i = 0; i < n; ++i) { const float g = gIn.next(); for (int c = 0; c < nch; ++c) t[c][i] = ch[c][i] * g; }
        ws.process (t, nch, n);
        b1.setTargets (q ("tone"), 1, 0);
        b1.process (t, nch, n);
        for (int i = 0; i < n; ++i) { const float g = gOut.next(); for (int c = 0; c < nch; ++c) t[c][i] *= g; }
        wet.set (q ("mix") / 100.0f); dry.set (1 - q ("mix") / 100.0f);
        mixDryWet();
        return;
    }
    if (kind == "clarity")
    {
        toStereo();
        const int fband = roundToInt (q ("fband")), cband = roundToInt (q ("cband")), mode = roundToInt (q ("mode"));
        const int sh = roundToInt (q ("fshape")) ? 1 : 0;
        auto law = [] (float v) { return 1.5f * std::pow (jmax (0.0f, v) / 10.0f, 1.6f); };
        for (int b = 0; b < 2; ++b)
            for (int s2 = 0; s2 < 2; ++s2) focusG[b][s2].set (fband == b + 1 && s2 == sh ? law (q ("focus")) : 0.0f);
        for (int i = 0; i < 4; ++i) clarG[i].set (cband == i + 1 ? law (q ("clarity")) : 0.0f);
        ffG.set (roundToInt (q ("ff")) ? 1.0f : 0.0f);
        selSt.set (mode == 0 ? 1.0f : 0.0f); selMid.set (mode == 1 ? 1.0f : 0.0f); selSide.set (mode == 2 ? 1.0f : 0.0f);
        wSt.set (mode == 2 ? 0.0f : 1.0f); wSide.set (mode == 2 ? 1.0f : 0.0f);
        gOut.set (dbToGain (q ("out")));
        for (int i = 0; i < n; ++i)
        {
            const float L = ch[0][i], R = ch[1][i];
            const float mid = 0.5f * (L + R), side = 0.5f * (L - R);
            const float st = selSt.next(), sm = selMid.next(), ss = selSide.next();
            const float eIn[2] = { st * L + sm * mid + ss * side, st * R + sm * mid + ss * side };
            float eOut[2] = { 0, 0 };
            for (int c = 0; c < 2; ++c)
            {
                for (int b = 0; b < 2; ++b)
                {
                    const float hp = focus[b][0][0].tick (eIn[c], c);   // red de paso alto compartida por la forma
                    const float tight = focus[b][0][1].tick (hp, c);
                    // la forma "diffuse" es solo el paso alto (se usa la misma red para no duplicar estado)
                    eOut[c] += tight * focusG[b][0].v + hp * focusG[b][1].v;
                }
                for (int k = 0; k < 4; ++k) eOut[c] += clar[k].tick (eIn[c], c) * clarG[k].v;
            }
            for (int b = 0; b < 2; ++b) { focusG[b][0].next(); focusG[b][1].next(); }
            for (int k = 0; k < 4; ++k) clarG[k].next();
            const float ff = ffG.next(), ws1 = wSt.next(), ws2 = wSide.next(), og = gOut.next();
            const float outL = ff * L + ws1 * eOut[0] + ws2 * eOut[0];
            const float outR = ff * R + ws1 * eOut[1] - ws2 * eOut[0];
            ch[0][i] = outL * og; ch[1][i] = outR * og;
        }
        return;
    }
}
}
