#include "fx/rtconsole/RtTape.h"

namespace syntri::rtc
{
using namespace juce;

var TapeSettings::toVar() const
{
    auto* o = new DynamicObject();
    Array<var> a, s, v, p, l;
    for (int i = 0; i < 8; ++i) { a.add (arm[(size_t) i]); s.add (src[(size_t) i]); v.add (vol[(size_t) i]); p.add (pan[(size_t) i]); }
    for (auto x : locs) l.add (x < 0 ? var() : var (x));
    o->setProperty ("arm", a); o->setProperty ("src", s); o->setProperty ("vol", v); o->setProperty ("pan", p); o->setProperty ("locs", l);
    o->setProperty ("pitch", pitch); o->setProperty ("warmth", warmth); o->setProperty ("hot", hot); o->setProperty ("digital", digital);
    o->setProperty ("dither", dither); o->setProperty ("autoPlay", autoPlay); o->setProperty ("autoReturn", autoReturn); o->setProperty ("autoRec", autoRec);
    o->setProperty ("nr", nr); o->setProperty ("clock", clock); o->setProperty ("monitor", monitor); o->setProperty ("model", model); o->setProperty ("quality", quality);
    return var (o);
}

TapeSettings TapeSettings::fromVar (const var& v)
{
    TapeSettings t;
    if (! v.isObject()) return t;
    for (int i = 0; i < 8; ++i)
    {
        if (auto* a = v["arm"].getArray(); a != nullptr && i < a->size()) t.arm[(size_t) i] = (int) (*a)[i];
        if (auto* a = v["src"].getArray(); a != nullptr && i < a->size()) t.src[(size_t) i] = (*a)[i].toString();
        if (auto* a = v["vol"].getArray(); a != nullptr && i < a->size()) t.vol[(size_t) i] = (float) (*a)[i];
        if (auto* a = v["pan"].getArray(); a != nullptr && i < a->size()) t.pan[(size_t) i] = (float) (*a)[i];
    }
    if (auto* a = v["locs"].getArray())
        for (int i = 0; i < 4 && i < a->size(); ++i) t.locs[(size_t) i] = (*a)[i].isVoid() ? -1.0 : (double) (*a)[i];
    auto f = [&v] (const char* k, float d) { return v.hasProperty (k) ? (float) v[k] : d; };
    auto b = [&v] (const char* k, bool d) { return v.hasProperty (k) ? (bool) v[k] : d; };
    auto s = [&v] (const char* k, const char* d) { return v.hasProperty (k) ? v[k].toString() : String (d); };
    t.pitch = f ("pitch", 0); t.warmth = f ("warmth", 35);
    t.hot = b ("hot", false); t.digital = b ("digital", false); t.dither = b ("dither", true);
    t.autoPlay = b ("autoPlay", false); t.autoReturn = b ("autoReturn", false); t.autoRec = b ("autoRec", false); t.nr = b ("nr", true);
    t.clock = s ("clock", "int"); t.monitor = s ("monitor", "console"); t.model = s ("model", "digital20"); t.quality = s ("quality", "std");
    return t;
}

void TapeMachine::prepare (double sampleRate, int maxBlock)
{
    sr = sampleRate;
    block = jmax (64, maxBlock);
    for (auto& w : work) w.assign ((size_t) block, 0.0f);
    for (auto& m : machines) m.prepare (sr);
    machineModel = {};
    for (int i = 0; i < numTracks; ++i) { volS[i].prepare (sr, 0.03); panS[i].prepare (sr, 0.03); }
    const SpinLock::ScopedLockType sl (lock);
    settingsDirty = true;
}

void TapeMachine::setSettings (const TapeSettings& t, const StringArray& roles)
{
    bool any = false;
    for (int i = 0; i < numTracks; ++i)
    {
        const auto& s = t.src[(size_t) i];
        int code = -1;
        if (s == "stL") code = 0;
        else if (s == "stR") code = 1;
        else if (s.length() == 2 && s[0] == 'g') code = 1 + (s[1] - '0');   // g1..g4 -> 2..5
        else if (s == "dub") code = 6;
        else if (s.startsWith ("ch:")) { const int k = roles.indexOf (s.substring (3)); if (k >= 0) code = 100 + k; }
        codes[(size_t) i] = code;
        any = any || code >= 0;
    }
    // las tomas solo se piden si hay algo que grabar o medir, o si se escucha la cinta
    active = any || t.monitor == "tape";
    const SpinLock::ScopedLockType sl (lock);
    pending = t;
    settingsDirty = true;
}

void TapeMachine::setLength (int64 samples)
{
    const SpinLock::ScopedLockType sl (lock);
    length = jmax ((int64) 0, samples);
    for (int i = 0; i < numTracks; ++i)
        if (has[(size_t) i].load()) data[(size_t) i].resize ((size_t) length, 0.0f);
}

void TapeMachine::setTrack (int i, std::vector<float> samples)
{
    const SpinLock::ScopedLockType sl (lock);
    samples.resize ((size_t) length, 0.0f);
    data[(size_t) i] = std::move (samples);
    has[(size_t) i] = true;
}

void TapeMachine::ensureTrack (int i)
{
    const SpinLock::ScopedLockType sl (lock);
    if ((int64) data[(size_t) i].size() != length) data[(size_t) i].resize ((size_t) length, 0.0f);
}

void TapeMachine::eraseTrack (int i)
{
    const SpinLock::ScopedLockType sl (lock);
    data[(size_t) i].clear();
    data[(size_t) i].shrink_to_fit();
    has[(size_t) i] = false;
    dirty[(size_t) i] = false;
}

void TapeMachine::process (const float* const* taps, int n, float* outL, float* outR)
{
    const SpinLock::ScopedTryLockType sl (lock);
    if (! sl.isLocked()) return;
    if (settingsDirty) { live = pending; settingsDirty = false; }
    const auto& t = live;
    const bool recNow = rec.load() && blockPlaying.load();
    const int64 pos = blockPos.load();
    const bool tapeModel = t.model != "digital20";
    if (tapeModel && machineModel != t.model + t.quality + (t.nr ? "1" : "0"))
    {
        for (auto& m : machines) m.set (t.model, t.quality, t.nr);
        machineModel = t.model + t.quality + (t.nr ? "1" : "0");
    }
    // pinchado automatico entre LOCATE 1 y LOCATE 2
    const int64 lo = t.autoRec && t.locs[0] >= 0 ? (int64) (t.locs[0] * sr) : 0;
    const int64 hi = t.autoRec && t.locs[1] >= 0 ? (int64) (t.locs[1] * sr) : length;
    const float k = 1.0f + t.warmth / 100.0f * 2.2f, ev = 0.08f * t.warmth / 100.0f, g = t.hot ? 1.995f : 1.0f;
    const float q = 524288.0f;   // 2^19: 20 bits con signo
    // etapa de entrada analogica (+4 / -10, calidez)
    for (int c = 0; c < numTracks; ++c)
    {
        float* w = work[c].data();
        const float* x = taps[c];
        for (int i = 0; i < n; ++i)
        {
            float v = x != nullptr ? x[i] : 0.0f;
            if (! t.digital) { v *= g; v = std::tanh (k * v + ev * v * v) / k; }
            w[i] = v;
        }
    }
    if (tapeModel)
        for (int p = 0; p < numTracks / 2; ++p) machines[(size_t) p].process (work[2 * p].data(), work[2 * p + 1].data(), n);   // la cinta da el color
    for (int c = 0; c < numTracks; ++c)
    {
        float* w = work[c].data();
        float pk = meter[(size_t) c].load();
        bool cl = false;
        const bool writeIt = recNow && t.arm[(size_t) c] != 0;
        if (writeIt && ! has[(size_t) c].load() && length > 0)
        {
            // pista nueva: se reserva fuera del hilo de audio (ver setLength); aqui solo se marca
        }
        auto& dst = data[(size_t) c];
        const bool canWrite = writeIt && (int64) dst.size() == length && length > 0;
        for (int i = 0; i < n; ++i)
        {
            float v = w[i], y;
            if (tapeModel) { y = jlimit (-1.0f, 1.0f, v); cl = cl || std::abs (v) > 1.0f; }
            else
            {
                if (t.clock == "adat") { const float d = v - prevV[c]; prevV[c] = v; v += d * (rnd.nextFloat() - 0.5f) * 0.06f; }
                float wv = v - err[c] * 0.5f;                                            // noise shaping sutil
                if (t.dither) wv += (rnd.nextFloat() - rnd.nextFloat()) / q;              // TPDF +-1 LSB
                y = std::round (wv * q) / q;
                if (y > 1.0f - 1.0f / q) { y = 1.0f - 1.0f / q; cl = true; } else if (y < -1.0f) { y = -1.0f; cl = true; }
                err[c] = y - wv;
            }
            pk = jmax (pk, std::abs (y));
            if (canWrite)
            {
                const int64 j = pos + i;
                if (j >= lo && j < hi && j >= 0 && j < length) dst[(size_t) j] = y;
            }
        }
        meter[(size_t) c] = pk;
        if (cl) clip[(size_t) c] = true;
        if (canWrite) { dirty[(size_t) c] = true; has[(size_t) c] = true; }
    }
    blockPos = pos + n;   // por si la consola parte el bloque en trozos
    // MONITOR: TAPE -> se escucha la cinta (8 pistas con su nivel y paneo, PITCH cambia la velocidad)
    if (t.monitor == "tape" && outL != nullptr && outR != nullptr)
    {
        FloatVectorOperations::clear (outL, n);
        FloatVectorOperations::clear (outR, n);
        if (blockPlaying.load())
        {
            const double rate = std::pow (2.0, t.pitch / 1200.0);
            for (int c = 0; c < numTracks; ++c)
            {
                if (! has[(size_t) c].load()) continue;
                const auto& d = data[(size_t) c];
                volS[c].set (t.vol[(size_t) c] <= -39.9f ? 0.0f : Decibels::decibelsToGain (t.vol[(size_t) c]));
                panS[c].set (t.pan[(size_t) c]);
                for (int i = 0; i < n; ++i)
                {
                    const double rp = (double) (pos + i) * rate;
                    const int64 i0 = (int64) rp;
                    if (i0 < 0 || i0 + 1 >= (int64) d.size()) continue;
                    const float fr = (float) (rp - (double) i0);
                    const float s = (d[(size_t) i0] + fr * (d[(size_t) i0 + 1] - d[(size_t) i0])) * volS[c].next();
                    const float pn = panS[c].next();
                    outL[i] += s * std::cos ((pn + 1.0f) * 0.25f * MathConstants<float>::pi);
                    outR[i] += s * std::sin ((pn + 1.0f) * 0.25f * MathConstants<float>::pi);
                }
            }
        }
    }
}
}
