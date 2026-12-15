#include "ChromaEngine.h"

namespace chroma
{
using namespace juce;

// ============================================================================ parametros
const std::vector<ParamSpec>& paramSpecs()
{
    static const std::vector<ParamSpec> s = [] {
        std::vector<ParamSpec> v;
        auto f = [&v] (const char* id, const char* name, float mn, float mx, float def, const char* unit = "") { ParamSpec p; p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = def; p.unit = unit; v.push_back (p); };
        auto c = [&v] (const char* id, const char* name, StringArray items, int def) { ParamSpec p; p.id = id; p.name = name; p.min = 0; p.max = (float) (items.size() - 1); p.def = (float) def; p.choices = items; v.push_back (p); };
        StringArray orders; for (int i = 0; i < 24; ++i) orders.add (orderLabel (i));
        // globales
        f ("mix", "Mix", 0, 1, 0.6f);
        f ("outLevel", "Output Level", -24, 12, 0, "dB");
        f ("inGain", "Input Calibration", -24, 24, 0, "dB");
        c ("order", "FX Order", orders, 0);
        c ("bypass", "Bypass", { "Off", "On" }, 0);
        c ("trails", "Trails", { "Off", "On" }, 1);
        c ("captureMode", "Capture", { "Pre-FX", "Post-FX" }, 1);
        c ("syncSource", "Sync", { "Host", "Tap" }, 0);
        f ("tempo", "Tap Tempo", 40, 240, 120, "BPM");
        // A CHARACTER
        c ("aFx", "Character Effect", effectNames (0), 0);
        c ("aOn", "Character On", { "Off", "On" }, 1);
        f ("aTilt", "Tilt", 0, 1, 0.5f);
        f ("aAmount", "Character Amount", 0, 1, 0.35f);
        f ("aSens", "Sensitivity", 0, 1, 0.5f);
        f ("aVol", "Character Effect Vol", -24, 12, 0, "dB");
        // B MOVEMENT
        c ("bFx", "Movement Effect", effectNames (1), 0);
        c ("bOn", "Movement On", { "Off", "On" }, 1);
        f ("bRate", "Rate", 0, 1, 0.4f);
        f ("bAmount", "Movement Amount", 0, 1, 0.35f);
        f ("bDrift", "Movement Drift", 0, 1, 0.0f);
        f ("bVol", "Movement Effect Vol", -24, 12, 0, "dB");
        c ("bSync", "Rate Sync", { "Free", "Sync" }, 0);
        // C DIFFUSION
        c ("cFx", "Diffusion Effect", effectNames (2), 0);
        c ("cOn", "Diffusion On", { "Off", "On" }, 1);
        f ("cTime", "Time", 0, 1, 0.45f);
        f ("cAmount", "Diffusion Amount", 0, 1, 0.35f);
        f ("cDrift", "Diffusion Drift", 0, 1, 0.0f);
        f ("cVol", "Diffusion Effect Vol", -24, 12, -3, "dB");
        c ("cSync", "Time Sync", { "Free", "Sync" }, 0);
        // D TEXTURE
        c ("dFx", "Texture Effect", effectNames (3), 0);
        c ("dOn", "Texture On", { "Off", "On" }, 1);
        f ("dAmount", "Texture Amount", 0, 1, 0.3f);
        c ("dFilter", "Filter Style", { "Tilt", "Low-Pass", "High-Pass" }, 0);
        f ("dVol", "Texture Effect Vol", -24, 12, 0, "dB");
        return v;
    }();
    return s;
}

int paramIndex (const String& id)
{
    const auto& s = paramSpecs();
    for (int i = 0; i < (int) s.size(); ++i) if (s[(size_t) i].id == id) return i;
    return -1;
}

std::array<int, 4> orderOf (int order)
{
    std::array<int, 4> p { 0, 1, 2, 3 };
    for (int k = 0; k < jlimit (0, 23, order); ++k) std::next_permutation (p.begin(), p.end());
    return p;
}

int orderIndexOf (const std::array<int, 4>& want)
{
    for (int i = 0; i < 24; ++i) if (orderOf (i) == want) return i;
    return 0;
}

String orderLabel (int order)
{
    const auto p = orderOf (order);
    String s;
    for (int i = 0; i < 4; ++i) s << (i ? " > " : "") << String::charToString ((juce_wchar) ('A' + p[(size_t) i]));
    return s;
}

namespace
{
    // divisiones de tempo: MOVEMENT (periodo del LFO) y DIFFUSION (tiempo de delay), en pulsos
    const double rateBeats[] = { 8, 4, 2, 4.0 / 3, 1, 2.0 / 3, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125 };
    const char* rateNames[] = { "2 compases", "1 compas", "1/2", "1/2T", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
    const double timeBeats[] = { 0.125, 1.0 / 6, 0.25, 1.0 / 3, 0.375, 0.5, 2.0 / 3, 0.75, 1, 4.0 / 3, 1.5, 2, 3, 4 };
    const char* timeNames[] = { "1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/2D", "1/1" };
}

StringArray syncDivisionNames (bool forTime)
{
    StringArray s;
    if (forTime) for (auto* n : timeNames) s.add (n); else for (auto* n : rateNames) s.add (n);
    return s;
}

double syncBeats (bool forTime, float norm)
{
    const int n = forTime ? (int) std::size (timeBeats) : (int) std::size (rateBeats);
    const int i = jlimit (0, n - 1, (int) std::round (norm * (n - 1)));
    return forTime ? timeBeats[i] : rateBeats[i];
}

// ============================================================================ motor
Engine::Engine()
{
    for (int i = 0; i < 4; ++i) modules[(size_t) i] = std::make_unique<Module> (i);
    const auto& s = paramSpecs();
    for (int i = 0; i < (int) s.size() && i < maxParams; ++i) effective[(size_t) i] = s[(size_t) i].def;
}

void Engine::prepare (double sampleRate, int maxBlock)
{
    sr = sampleRate;
    block = jmax (32, maxBlock);
    for (auto& m : modules) m->prepare (sr, block);
    dryBuf.setSize (2, block);
    wetBuf.setSize (2, block);
    cBuf.setSize (2, (int) (30.0 * sr) + 1);
    cBuf.clear();
    reset();
}

void Engine::reset()
{
    for (auto& m : modules) m->reset();
    cState = cIdle; cLen = 0; cWrite = 0; cRead = 0; cGain = 0; cLenSec = 0;
}

void Engine::setHostInfo (double bpm, bool playing, double ppq)
{
    hostBpm = bpm; hostPlaying = playing; hostPpq = ppq;
}

void Engine::tap()
{
    const double now = Time::getMillisecondCounterHiRes() * 0.001;
    if (! taps.empty() && now - taps.back() > 2.0) taps.clear();
    taps.push_back (now);
    if (taps.size() > 5) taps.erase (taps.begin());
    if (taps.size() >= 2)
    {
        const double avg = (taps.back() - taps.front()) / (double) (taps.size() - 1);
        const double bpm = jlimit (40.0, 240.0, 60.0 / avg);
        if (requestParam) { requestParam (paramIndex ("tempo"), (float) bpm); requestParam (paramIndex ("syncSource"), 1.0f); }
    }
}

// ---------------------------------------------------------------------------- GESTURE
void Engine::gestureButton()
{
    const int s = gState.load();
    if (s == gRecording)
    {
        // fin de la grabacion: el bucle dura lo grabado (redondeado a pulsos si hay tempo)
        double len = clock - gStart;
        const double beat = 60.0 / jmax (40.0, bpmNow.load());
        len = jmax (beat, std::round (len / beat) * beat);
        gLen = len;
        gState = gPlaying;
        return;
    }
    const SpinLock::ScopedLockType sl (gLock);
    gEvents.clear();
    gHas.fill (false);
    gLen = 0;
    gState = gArmed;   // empieza a grabar al tocar la primera perilla
}

void Engine::gestureClear()
{
    const SpinLock::ScopedLockType sl (gLock);
    gEvents.clear(); gHas.fill (false); gLen = 0; gState = gIdle;
}

void Engine::gestureTouch (int index, float v)
{
    if (index < 0 || index >= maxParams) return;
    const SpinLock::ScopedLockType sl (gLock);
    if (gState.load() == gArmed) { gStart = clock; gState = gRecording; }
    if (gState.load() != gRecording) return;
    gEvents.push_back ({ clock - gStart, index, v });
}

var Engine::gestureToVar() const
{
    auto* o = new DynamicObject();
    o->setProperty ("length", gLen.load());
    Array<var> ev;
    {
        const SpinLock::ScopedLockType sl (const_cast<SpinLock&> (gLock));
        for (auto& e : gEvents)
        {
            Array<var> x; x.add (e.t); x.add (paramSpecs()[(size_t) e.idx].id); x.add (e.v);
            ev.add (x);
        }
    }
    o->setProperty ("events", ev);
    return var (o);
}

void Engine::gestureFromVar (const var& v)
{
    const SpinLock::ScopedLockType sl (gLock);
    gEvents.clear(); gHas.fill (false);
    if (auto* a = v["events"].getArray())
        for (auto& e : *a)
            if (auto* x = e.getArray(); x != nullptr && x->size() == 3)
                if (const int idx = paramIndex ((*x)[1].toString()); idx >= 0) gEvents.push_back ({ (double) (*x)[0], idx, (float) (*x)[2] });
    gLen = (double) v.getProperty ("length", 0.0);
    gState = (gLen.load() > 0 && ! gEvents.empty()) ? gPlaying : gIdle;
}

void Engine::applyGesture (float* v, int n)
{
    if (gState.load() != gPlaying || gLen.load() <= 0) return;
    const SpinLock::ScopedTryLockType sl (gLock);
    if (! sl.isLocked()) return;
    const double len = gLen.load();
    // con el host en marcha, el bucle va pegado a la linea de tiempo; si no, corre libre
    const double pos = hostPlaying && hostBpm > 0 ? std::fmod (hostPpq * 60.0 / hostBpm, len) : std::fmod (clock - gStart, len);
    gHas.fill (false);
    for (auto& e : gEvents)
    {
        if (e.t > pos) break;
        gValue[(size_t) e.idx] = e.v; gHas[(size_t) e.idx] = true;
    }
    // antes del primer evento de cada perilla: su ultimo valor del bucle (para que de la vuelta sin saltos)
    for (auto it = gEvents.rbegin(); it != gEvents.rend(); ++it)
        if (! gHas[(size_t) it->idx]) { gValue[(size_t) it->idx] = it->v; gHas[(size_t) it->idx] = true; }
    for (int i = 0; i < n && i < maxParams; ++i) if (gHas[(size_t) i]) v[i] = gValue[(size_t) i];
}

// ---------------------------------------------------------------------------- CAPTURE
void Engine::captureButton()
{
    switch (cState.load())
    {
        case cIdle: cWrite = 0; cLen = 0; cState = cRecording; break;
        case cRecording: cLen = jmax ((int) (0.05 * sr), cWrite); cRead = 0; cLenSec = cLen / sr; cState = cLooping; break;
        default: cState = cFading; break;
    }
}

void Engine::captureStop() { if (cState.load() != cIdle) cState = cFading; }

// ---------------------------------------------------------------------------- proceso
void Engine::process (AudioBuffer<float>& buffer, const float* in)
{
    const int n = buffer.getNumSamples();
    const int chs = buffer.getNumChannels();
    if (n <= 0 || chs <= 0) return;
    if (n > block)
    {
        // bloques mayores de lo preparado: por trozos
        for (int o = 0; o < n; o += block)
        {
            const int m = jmin (block, n - o);
            AudioBuffer<float> part (buffer.getArrayOfWritePointers(), chs, o, m);
            process (part, in);
        }
        return;
    }
    const auto& specs = paramSpecs();
    const int np = jmin ((int) specs.size(), maxParams);
    float v[maxParams];
    for (int i = 0; i < np; ++i) v[i] = in[i];
    applyGesture (v, np);
    for (int i = 0; i < np; ++i) effective[(size_t) i] = v[i];
    auto P = [&v] (const char* id) { return v[paramIndex (id)]; };

    // tempo
    const bool useHost = P ("syncSource") < 0.5f && hostBpm > 0;
    const double bpm = useHost ? hostBpm : (double) P ("tempo");
    bpmNow = bpm;
    beatPhase = std::fmod (hostPlaying && useHost ? hostPpq : clock * bpm / 60.0, 1.0);

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (chs > 1 ? 1 : 0);
    float* dL = dryBuf.getWritePointer (0); float* dR = dryBuf.getWritePointer (1);
    float* wL = wetBuf.getWritePointer (0); float* wR = wetBuf.getWritePointer (1);

    // entrada calibrada y LED de headroom
    const float inTarget = Decibels::decibelsToGain (P ("inGain"));
    float ip = 0;
    for (int i = 0; i < n; ++i)
    {
        inS += 0.002f * (inTarget - inS);
        dL[i] = L[i]; dR[i] = chs > 1 ? R[i] : L[i];          // original (para el bypass)
        wL[i] = dL[i] * inS; wR[i] = dR[i] * inS;
        ip = jmax (ip, jmax (std::abs (wL[i]), std::abs (wR[i])));
    }
    inPeak = jmax (inPeak.load(), ip);
    hrPeak = jmax (hrPeak, ip);
    hrCount += n;
    if (hrCount > (int) (0.3 * sr))
    {
        const float db = Decibels::gainToDecibels (hrPeak, -100.0f);
        headroom = db < -18 ? 0 : db < -9 ? 1 : db < -3 ? 2 : 3;
        hrPeak = 0; hrCount = 0;
    }

    // CAPTURE antes de los efectos: graba la entrada y la repite dentro de la cadena
    const bool capPre = P ("captureMode") < 0.5f;
    auto captureIo = [this, n] (float* l, float* r, bool addPlayback) {
        const int st = cState.load();
        if (st == cRecording)
        {
            for (int i = 0; i < n && cWrite < cBuf.getNumSamples(); ++i) { cBuf.setSample (0, cWrite, l[i]); cBuf.setSample (1, cWrite, r[i]); ++cWrite; }
            if (cWrite >= cBuf.getNumSamples()) { cLen = cWrite; cRead = 0; cLenSec = cLen / sr; cState = cLooping; }
        }
        if ((st == cLooping || st == cFading) && cLen > 0 && addPlayback)
        {
            const int xf = jmin (cLen / 4, (int) (0.02 * sr));   // fundido en el punto de bucle (sin clic)
            for (int i = 0; i < n; ++i)
            {
                const float target = cState.load() == cFading ? 0.0f : 1.0f;
                cGain += (target - cGain) * 0.0015f;
                float a = cBuf.getSample (0, cRead), b = cBuf.getSample (1, cRead);
                if (cRead >= cLen - xf && xf > 0)
                {
                    const float t = (float) (cRead - (cLen - xf)) / (float) xf;
                    const int j = cRead - (cLen - xf);
                    a = a * (1.0f - t) + cBuf.getSample (0, j) * t; b = b * (1.0f - t) + cBuf.getSample (1, j) * t;
                }
                l[i] += a * cGain; r[i] += b * cGain;
                if (++cRead >= cLen) cRead = xf;
            }
            if (cState.load() == cFading && cGain < 0.001f) { cState = cIdle; cGain = 0; }
        }
    };
    if (capPre) captureIo (wL, wR, true);

    // cadena de modulos en el orden elegido
    const auto order = orderOf ((int) std::round (P ("order")));
    const bool trails = P ("trails") > 0.5f;
    for (int k = 0; k < 4; ++k)
    {
        const int mi = order[(size_t) k];
        Module::State st;
        st.trails = trails;
        switch (mi)
        {
            case 0:
                st.fx = (int) std::round (P ("aFx")); st.on = P ("aOn") > 0.5f;
                st.p1 = P ("aTilt"); st.amount = P ("aAmount"); st.sec = P ("aSens"); st.volDb = P ("aVol");
                break;
            case 1:
                st.fx = (int) std::round (P ("bFx")); st.on = P ("bOn") > 0.5f;
                st.p1 = P ("bRate"); st.amount = P ("bAmount"); st.sec = P ("bDrift"); st.volDb = P ("bVol");
                st.rateHz = P ("bSync") > 0.5f ? (bpm / 60.0) / syncBeats (false, st.p1) : 0.05 * std::pow (240.0, (double) st.p1);
                break;
            case 2:
                st.fx = (int) std::round (P ("cFx")); st.on = P ("cOn") > 0.5f;
                st.p1 = P ("cTime"); st.amount = P ("cAmount"); st.sec = P ("cDrift"); st.volDb = P ("cVol");
                st.timeSec = P ("cSync") > 0.5f ? syncBeats (true, st.p1) * 60.0 / bpm : 0.02 * std::pow (75.0, (double) st.p1);
                break;
            default:
                st.fx = (int) std::round (P ("dFx")); st.on = P ("dOn") > 0.5f;
                st.amount = P ("dAmount"); st.filterStyle = (int) std::round (P ("dFilter")); st.volDb = P ("dVol");
                break;
        }
        st.fx = jlimit (0, 4, st.fx);
        modules[(size_t) mi]->process (wL, wR, n, st);
        moduleLevel[(size_t) mi] = modules[(size_t) mi]->activity();
    }

    // MIX, OUTPUT LEVEL, bypass y CAPTURE despues de los efectos
    const float mixT = P ("mix"), outT = Decibels::decibelsToGain (P ("outLevel"));
    const float byT = P ("bypass") > 0.5f ? 0.0f : 1.0f;
    float op = 0;
    for (int i = 0; i < n; ++i)
    {
        mixS += 0.002f * (mixT - mixS); outS += 0.002f * (outT - outS); bypassGain += 0.002f * (byT - bypassGain);
        const float cl = dL[i] * inS, cr = dR[i] * inS;
        wL[i] = (cl * (1.0f - mixS) + wL[i] * mixS) * outS;
        wR[i] = (cr * (1.0f - mixS) + wR[i] * mixS) * outS;
    }
    if (! capPre) captureIo (wL, wR, true);
    for (int i = 0; i < n; ++i)
    {
        const float l = dL[i] * (1.0f - bypassGain) + wL[i] * bypassGain, r = dR[i] * (1.0f - bypassGain) + wR[i] * bypassGain;
        L[i] = l; if (chs > 1) R[i] = r;
        op = jmax (op, jmax (std::abs (l), std::abs (r)));
    }
    outPeak = jmax (outPeak.load(), op);
    clock += n / sr;
}

// ============================================================================ presets
var Preset::toVar() const
{
    auto* o = new DynamicObject();
    o->setProperty ("name", name);
    auto* vals = new DynamicObject();
    for (auto& [k, x] : values) vals->setProperty (k, x);
    o->setProperty ("values", var (vals));
    if (! gesture.isVoid()) o->setProperty ("gesture", gesture);
    return var (o);
}

Preset Preset::fromVar (const var& v)
{
    Preset p;
    p.name = v["name"].toString();
    if (auto* o = v["values"].getDynamicObject())
        for (auto& e : o->getProperties()) p.values[e.name.toString()] = (float) e.value;
    p.gesture = v["gesture"];
    return p;
}

String Presets::slotName (int i) { return String::charToString ((juce_wchar) ('A' + i / slots)) + String (i % slots + 1).paddedLeft ('0', 2); }

File Presets::defaultFile()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("ChromaSuite").getChildFile ("presets.json");
}

Presets::Presets() { restoreFactory(); }

void Presets::restoreFactory()
{
    for (auto& u : user) u.reset();
    const auto& f = factory();
    for (int i = 0; i < (int) f.size() && i < slots; ++i) user[(size_t) i] = f[(size_t) i];
}

void Presets::load (const File& f)
{
    if (! f.existsAsFile()) { restoreFactory(); return; }
    const auto v = JSON::parse (f);
    if (auto* a = v["slots"].getArray())
    {
        for (auto& u : user) u.reset();
        for (int i = 0; i < a->size() && i < total; ++i)
            if ((*a)[i].isObject()) user[(size_t) i] = Preset::fromVar ((*a)[i]);
    }
}

bool Presets::save (const File& f) const
{
    f.getParentDirectory().createDirectory();
    Array<var> a;
    for (auto& u : user) a.add (u.has_value() ? u->toVar() : var());
    auto* o = new DynamicObject();
    o->setProperty ("format", "ChromaSuite presets 1");
    o->setProperty ("slots", a);
    return f.replaceWithText (JSON::toString (var (o)));
}

const std::vector<Preset>& Presets::factory()
{
    static const std::vector<Preset> f = [] {
        std::vector<Preset> v;
        auto add = [&v] (const char* name, std::initializer_list<std::pair<const char*, float>> vals) {
            Preset p; p.name = name;
            for (auto& s : paramSpecs()) p.values[s.id] = s.def;
            p.values["aOn"] = 0; p.values["bOn"] = 0; p.values["cOn"] = 0; p.values["dOn"] = 0;
            for (auto& [k, x] : vals) p.values[k] = x;
            v.push_back (p);
        };
        // fx: A 0 drive 1 sweeten 2 fuzz 3 howl 4 swell | B 0 doubler 1 vibrato 2 phaser 3 tremolo 4 pitch
        //     C 0 cascade 1 reels 2 space 3 collage 4 reverse | D 0 filter 1 squash 2 cassette 3 broken 4 interference
        add ("Warm Tape Console", { { "aOn", 1 }, { "aFx", 1 }, { "aAmount", 0.45f }, { "aTilt", 0.45f }, { "cOn", 1 }, { "cFx", 1 }, { "cTime", 0.42f }, { "cAmount", 0.3f }, { "cDrift", 0.25f },
                                    { "dOn", 1 }, { "dFx", 2 }, { "dAmount", 0.25f }, { "mix", 0.7f } });
        add ("Lo-Fi Cassette Dream", { { "bOn", 1 }, { "bFx", 1 }, { "bRate", 0.3f }, { "bAmount", 0.25f }, { "bDrift", 0.5f }, { "cOn", 1 }, { "cFx", 2 }, { "cTime", 0.55f }, { "cAmount", 0.5f },
                                       { "dOn", 1 }, { "dFx", 2 }, { "dAmount", 0.75f }, { "mix", 0.8f } });
        add ("Reverse Space Swell", { { "aOn", 1 }, { "aFx", 4 }, { "aAmount", 0.55f }, { "cOn", 1 }, { "cFx", 4 }, { "cTime", 0.6f }, { "cAmount", 0.45f }, { "order", 2 },
                                      { "dOn", 1 }, { "dFx", 0 }, { "dFilter", 1 }, { "dAmount", 0.3f }, { "mix", 0.75f } });
        add ("Broken Radio Fuzz", { { "aOn", 1 }, { "aFx", 2 }, { "aAmount", 0.6f }, { "aTilt", 0.6f }, { "dOn", 1 }, { "dFx", 4 }, { "dAmount", 0.65f }, { "mix", 0.9f } });
        add ("Stereo Studio Doubler", { { "bOn", 1 }, { "bFx", 0 }, { "bRate", 0.25f }, { "bAmount", 0.4f }, { "bDrift", 0.3f }, { "aOn", 1 }, { "aFx", 1 }, { "aAmount", 0.25f }, { "mix", 1.0f } });
        add ("Ambient Collage", { { "cOn", 1 }, { "cFx", 3 }, { "cTime", 0.55f }, { "cAmount", 0.55f }, { "cDrift", 0.6f }, { "bOn", 1 }, { "bFx", 1 }, { "bRate", 0.2f }, { "bAmount", 0.15f },
                                  { "dOn", 1 }, { "dFx", 0 }, { "dFilter", 1 }, { "dAmount", 0.25f }, { "mix", 0.65f } });
        add ("Sweet Vibrato Keys", { { "aOn", 1 }, { "aFx", 1 }, { "aAmount", 0.35f }, { "bOn", 1 }, { "bFx", 1 }, { "bRate", 0.45f }, { "bAmount", 0.4f }, { "mix", 1.0f } });
        add ("Howling Wah Lead", { { "aOn", 1 }, { "aFx", 3 }, { "aAmount", 0.6f }, { "cOn", 1 }, { "cFx", 0 }, { "cTime", 0.5f }, { "cAmount", 0.3f }, { "mix", 1.0f } });
        add ("Phase Garden", { { "bOn", 1 }, { "bFx", 2 }, { "bRate", 0.3f }, { "bAmount", 0.6f }, { "cOn", 1 }, { "cFx", 2 }, { "cTime", 0.4f }, { "cAmount", 0.35f }, { "mix", 0.8f } });
        add ("Choppy Tremolo Surf", { { "bOn", 1 }, { "bFx", 3 }, { "bRate", 0.55f }, { "bAmount", 0.85f }, { "cOn", 1 }, { "cFx", 2 }, { "cTime", 0.3f }, { "cAmount", 0.3f }, { "mix", 1.0f } });
        add ("Octave Ghost", { { "bOn", 1 }, { "bFx", 4 }, { "bAmount", 0.0f }, { "bRate", 0.3f }, { "cOn", 1 }, { "cFx", 2 }, { "cTime", 0.6f }, { "cAmount", 0.5f }, { "mix", 0.5f } });
        add ("Cascade Dub Echo", { { "cOn", 1 }, { "cFx", 0 }, { "cTime", 0.62f }, { "cAmount", 0.72f }, { "cDrift", 0.3f }, { "cSync", 1 }, { "dOn", 1 }, { "dFx", 0 }, { "dFilter", 2 }, { "dAmount", 0.25f },
                                   { "mix", 0.6f } });
        add ("Squashed Drums", { { "aOn", 1 }, { "aFx", 0 }, { "aAmount", 0.3f }, { "dOn", 1 }, { "dFx", 1 }, { "dAmount", 0.75f }, { "mix", 1.0f } });
        add ("Telephone Line", { { "dOn", 1 }, { "dFx", 4 }, { "dAmount", 0.9f }, { "aOn", 1 }, { "aFx", 0 }, { "aAmount", 0.3f }, { "mix", 1.0f } });
        add ("Shimmer Cloud", { { "bOn", 1 }, { "bFx", 4 }, { "bAmount", 1.0f }, { "bRate", 0.2f }, { "cOn", 1 }, { "cFx", 2 }, { "cTime", 0.85f }, { "cAmount", 0.8f }, { "cDrift", 0.4f }, { "mix", 0.55f } });
        add ("Fuzz Wall", { { "aOn", 1 }, { "aFx", 2 }, { "aAmount", 0.9f }, { "aTilt", 0.4f }, { "dOn", 1 }, { "dFx", 1 }, { "dAmount", 0.5f }, { "mix", 1.0f } });
        add ("Clean Slapback", { { "cOn", 1 }, { "cFx", 1 }, { "cTime", 0.3f }, { "cAmount", 0.1f }, { "mix", 0.8f } });
        add ("Tape Wobble Pad", { { "bOn", 1 }, { "bFx", 1 }, { "bRate", 0.15f }, { "bAmount", 0.3f }, { "bDrift", 0.7f }, { "cOn", 1 }, { "cFx", 1 }, { "cTime", 0.6f }, { "cAmount", 0.55f }, { "cDrift", 0.6f },
                                  { "dOn", 1 }, { "dFx", 2 }, { "dAmount", 0.5f }, { "mix", 0.7f } });
        add ("Glitch Machine", { { "cOn", 1 }, { "cFx", 3 }, { "cTime", 0.3f }, { "cAmount", 0.45f }, { "cDrift", 0.9f }, { "dOn", 1 }, { "dFx", 3 }, { "dAmount", 0.6f }, { "mix", 0.8f } });
        add ("Init (limpio)", {});
        return v;
    }();
    return f;
}
}
