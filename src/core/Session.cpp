#include "core/Session.h"
#include "fx/rtconsole/RtConsole.h"
#include "core/Processing.h"

namespace syntri
{
using namespace juce;

// ============================================================================
void ClipAudio::buildPeaks()
{
    const int len = buffer.getNumSamples();
    const int blocks = (len + peakBlock - 1) / peakBlock;
    peaks.assign ((size_t) blocks, { 0.0f, 0.0f });
    for (int b = 0; b < blocks; ++b)
    {
        float mn = 0.0f, mx = 0.0f;
        const int s = b * peakBlock, n = jmin (peakBlock, len - s);
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            auto r = FloatVectorOperations::findMinAndMax (buffer.getReadPointer (ch) + s, n);
            mn = jmin (mn, r.getStart());
            mx = jmax (mx, r.getEnd());
        }
        peaks[(size_t) b] = { mn, mx };
    }
}

float Envelope::valueAt (double t) const
{
    if (points.empty())
        return defaultValue;
    if (t <= points.front().time)
        return points.front().value;
    if (t >= points.back().time)
        return points.back().value;
    auto it = std::upper_bound (points.begin(), points.end(), t, [] (double tt, const EnvelopePoint& p) { return tt < p.time; });
    const auto& b = *it;
    const auto& a = *(it - 1);
    const double f = (t - a.time) / jmax (1.0e-9, b.time - a.time);
    return (float) (a.value + (b.value - a.value) * f);
}

// ============================================================================
// Automatizacion
// ============================================================================
void AutomationLane::parseTarget()
{
    slot = param = -1;
    if (target == "vol") kind = vol;
    else if (target == "pan") kind = pan;
    else if (target == "mute") kind = mute;
    else if (target.startsWith ("fx:"))
    {
        kind = fx;
        auto rest = target.substring (3);
        slot = rest.upToFirstOccurrenceOf (":", false, false).getIntValue();
        param = rest.fromFirstOccurrenceOf (":", false, false).getIntValue();
    }
    else kind = unknown;
}

float AutomationLane::valueAt (double t) const
{
    if (points.empty()) return 0.0f;
    if (t <= points.front().time) return points.front().value;
    if (t >= points.back().time) return points.back().value;
    auto it = std::upper_bound (points.begin(), points.end(), t, [] (double tt, const EnvelopePoint& p) { return tt < p.time; });
    const auto& b = *it;
    const auto& a = *(it - 1);
    const double f = (t - a.time) / jmax (1.0e-9, b.time - a.time);
    return (float) (a.value + (b.value - a.value) * f);
}

StringArray autoModeNames() { return { "Off", "Read", "Touch", "Latch", "Write" }; }

namespace automation
{
    float volNormToDb (float n) { return n <= 0.001f ? -96.0f : jmap (jlimit (0.0f, 1.0f, n), -70.0f, 12.0f); }
    float dbToVolNorm (float db) { return db <= -70.0f ? 0.0f : jlimit (0.0f, 1.0f, (db + 70.0f) / 82.0f); }
    String targetName (const String& t)
    {
        if (t == "vol") return "Volumen";
        if (t == "pan") return "Paneo";
        if (t == "mute") return "Mute";
        if (t.startsWith ("fx:"))
        {
            auto rest = t.substring (3);
            return "Insert " + String (rest.upToFirstOccurrenceOf (":", false, false).getIntValue() + 1)
                   + " - param " + String (rest.fromFirstOccurrenceOf (":", false, false).getIntValue() + 1);
        }
        return t;
    }
    const AutomationLane* find (const std::vector<AutomationLane>& lanes, int kind)
    {
        for (auto& l : lanes)
            if (l.kind == kind && ! l.points.empty())
                return &l;
        return nullptr;
    }
    AutomationLane* findTarget (std::vector<AutomationLane>& lanes, const String& target)
    {
        for (auto& l : lanes)
            if (l.target == target)
                return &l;
        return nullptr;
    }
}

std::vector<AutomationLane>* Session::lanesFor (SessionState& s, int ai)
{
    if (ai == masterAutoIndex) return &s.masterAutomation;
    if (ai >= maxTracks) return isPositiveAndBelow (ai - maxTracks, (int) s.buses.size()) ? &s.buses[(size_t) (ai - maxTracks)].automation : nullptr;
    return isPositiveAndBelow (ai, (int) s.tracks.size()) ? &s.tracks[(size_t) ai].automation : nullptr;
}

const std::vector<AutomationLane>* Session::lanesFor (const SessionState& s, int ai)
{
    return lanesFor (const_cast<SessionState&> (s), ai);
}

AutoMode Session::modeFor (const SessionState& s, int ai)
{
    if (ai == masterAutoIndex) return s.masterAutoMode;
    if (ai >= maxTracks) return isPositiveAndBelow (ai - maxTracks, (int) s.buses.size()) ? s.buses[(size_t) (ai - maxTracks)].autoMode : AutoMode::off;
    return isPositiveAndBelow (ai, (int) s.tracks.size()) ? s.tracks[(size_t) ai].autoMode : AutoMode::off;
}

void Session::writeAutomation (int ai, const String& target, double t0, double t1, float value)
{
    if (t1 < t0) std::swap (t0, t1);
    modifyLive ([&] (SessionState& st) {
        auto* lanes = lanesFor (st, ai);
        if (lanes == nullptr) return;
        auto* lane = automation::findTarget (*lanes, target);
        if (lane == nullptr)
        {
            AutomationLane l;
            l.target = target;
            l.parseTarget();
            lanes->push_back (l);
            lane = &lanes->back();
        }
        auto& pts = lane->points;
        // valor previo justo antes del tramo, para no deformar lo anterior
        const bool hadBefore = ! pts.empty() && pts.front().time < t0;
        const float before = lane->valueAt (t0);
        pts.erase (std::remove_if (pts.begin(), pts.end(), [&] (const EnvelopePoint& p) { return (p.time > t0 || (! hadBefore && p.time >= t0)) && p.time <= t1; }), pts.end());
        auto insertPt = [&] (double t, float v) {
            auto it = std::lower_bound (pts.begin(), pts.end(), t, [] (const EnvelopePoint& p, double tt) { return p.time < tt; });
            pts.insert (it, { t, v });
        };
        // tramo constante: escalon en t0 (conservando lo anterior) y valor hasta t1
        if (hadBefore && std::none_of (pts.begin(), pts.end(), [&] (const EnvelopePoint& p) { return std::abs (p.time - t0) < 1.0e-6; }))
            insertPt (t0, before);
        insertPt (hadBefore ? t0 + 0.0005 : t0, value);
        insertPt (t1, value);
        // Adelgaza: quita puntos intermedios colineales con el mismo valor
        for (size_t i = 1; i + 1 < pts.size();)
        {
            if (std::abs (pts[i - 1].value - pts[i].value) < 1.0e-4f && std::abs (pts[i].value - pts[i + 1].value) < 1.0e-4f)
                pts.erase (pts.begin() + (long) i);
            else
                ++i;
        }
    });
}

void Session::applyFxAutomation (TrackInsertProcessor* ins, const std::vector<AutomationLane>& lanes, AutoMode mode, uint8 tb, double t)
{
    if (ins == nullptr || mode == AutoMode::off || mode == AutoMode::write || (tb & touchFx) != 0)
        return;
    for (auto& l : lanes)
        if (l.kind == AutomationLane::fx && ! l.points.empty())
            ins->setAutomatedParameter (l.slot, l.param, l.valueAt (t));
}

bool Envelope::isFlat() const
{
    for (auto& p : points)
        if (std::abs (p.value - (points.empty() ? defaultValue : points.front().value)) > 1.0e-6f)
            return false;
    return true;
}

// ============================================================================
namespace
{
    class SnapshotAction : public UndoableAction
    {
    public:
        SnapshotAction (Session& s, SessionState b, SessionState a) : session (s), before (std::move (b)), after (std::move (a)) {}
        bool perform() override { session.setStateInternal (after); return true; }
        bool undo() override    { session.setStateInternal (before); return true; }
        int getSizeInUnits() override { return 1; }

    private:
        Session& session;
        SessionState before, after;
    };

    const uint32 trackColours[] = { 0xff00ff66, 0xff4da6ff, 0xffffe14d, 0xffff7a45, 0xffc080ff, 0xff40e0d0, 0xffff6fa8, 0xffb0ff40 };
}

Session::Session()
{
    lastGain.fill (-1.0f);
    reset (44100.0, 8);
}

Session::~Session() = default;

void Session::reset (double sr, int numTracks)
{
    SessionState s;
    for (int i = 0; i < jlimit (1, maxTracks, numTracks); ++i)
    {
        Track t;
        t.uid = nextTrackUid();
        t.name = "Pista " + String (i + 1);
        t.colour = trackColours[i % 8];
        t.inputPair = i % 2 == 0 ? -1 : -2; // por defecto: entradas mono 1 y 2 alternas
        s.tracks.push_back (t);
    }
    {
        const ScopedLock sl (lock);
        state = s;
        sampleRate = sr;
    }
    clearInsertProcessors();
    undo.clearUndoHistory();
    cursor = selStart = selEnd = 0.0;
    selectedTrack = 0;
    selectedClip = -1;
    projectFile = File();
    changed = false;
    sendChangeMessage();
}

double Session::getLengthSeconds() const
{
    double len = 0.0;
    for (auto& t : state.tracks)
        for (auto& c : t.clips)
            len = jmax (len, c.end());
    return len;
}

int64 Session::getSourceLength() const
{
    // Se permite reproducir/grabar mas alla del ultimo clip (hasta 3 h)
    return (int64) ((getLengthSeconds() + 3.0 * 3600.0) * sampleRate);
}

void Session::setStateInternal (const SessionState& s)
{
    {
        const ScopedLock sl (lock);
        state = s;
    }
    changed = true;
    sendChangeMessage();
}

void Session::modify (const String& actionName, const std::function<void (SessionState&)>& fn)
{
    SessionState before = state;
    SessionState after = state;
    fn (after);
    undo.beginNewTransaction (actionName);
    undo.perform (new SnapshotAction (*this, std::move (before), std::move (after)), actionName);
}

void Session::modifyLive (const std::function<void (SessionState&)>& fn)
{
    {
        const ScopedLock sl (lock);
        fn (state);
    }
    changed = true;
    sendChangeMessage();
}

void Session::beginGesture()
{
    gestureStart = state;
    inGesture = true;
}

void Session::commitGesture (const String& actionName)
{
    if (! inGesture)
        return;
    inGesture = false;
    undo.beginNewTransaction (actionName);
    undo.perform (new SnapshotAction (*this, gestureStart, state), actionName);
}

int Session::addTrack()
{
    if ((int) state.tracks.size() >= maxTracks)
        return -1;
    const int idx = (int) state.tracks.size();
    const int uid = nextTrackUid();
    modify ("Agregar pista", [idx, uid] (SessionState& s) {
        Track t;
        t.uid = uid;
        t.name = "Pista " + String (idx + 1);
        t.colour = trackColours[idx % 8];
        t.inputPair = -(idx % 2) - 1;
        s.tracks.push_back (t);
    });
    return idx;
}

int Session::addBus()
{
    const int idx = (int) state.buses.size();
    modify ("Agregar bus", [idx] (SessionState& s) {
        Bus b;
        b.name = "Bus " + String (idx + 1);
        s.buses.push_back (b);
    });
    return idx;
}

std::shared_ptr<ClipAudio> Session::makeAudio (AudioBuffer<float>&& data, double rate, const String& name)
{
    auto a = std::make_shared<ClipAudio>();
    a->buffer = resampleBuffer (data, rate, sampleRate);
    a->name = name;
    a->buildPeaks();
    return a;
}

std::shared_ptr<ClipAudio> Session::importAudio (const File& f, AudioFormatManager& fm, String& error)
{
    std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr)
    {
        error = "Formato no soportado: " + f.getFileName();
        return nullptr;
    }
    AudioBuffer<float> data ((int) jmax (1u, reader->numChannels), (int) reader->lengthInSamples);
    reader->read (&data, 0, data.getNumSamples(), 0, true, true);
    auto a = makeAudio (std::move (data), reader->sampleRate, f.getFileNameWithoutExtension());
    a->file = f;
    return a;
}

void Session::setInsertProcessor (int uid, std::shared_ptr<TrackInsertProcessor> p)
{
    if (p != nullptr)
        p->prepare (sampleRate, 4096);
    const ScopedLock sl (lock);
    if (p == nullptr)
        inserts.erase (uid);
    else
        inserts[uid] = std::move (p);
}

std::shared_ptr<TrackInsertProcessor> Session::getInsertProcessor (int uid) const
{
    auto it = inserts.find (uid);
    return it != inserts.end() ? it->second : nullptr;
}

void Session::clearInsertProcessors()
{
    std::map<int, std::shared_ptr<TrackInsertProcessor>> old;
    {
        const ScopedLock sl (lock);
        std::swap (old, inserts);
    }
}

float Session::getBusPeak (int bus) const
{
    return isPositiveAndBelow (bus, 16) ? const_cast<Session*> (this)->busPeaks[(size_t) bus].exchange (0.0f) : 0.0f;
}

float Session::getMasterPeak (int ch) const
{
    return const_cast<Session*> (this)->masterPeaks[(size_t) jlimit (0, 1, ch)].exchange (0.0f);
}

float Session::getTrackPeak (int track) const
{
    return isPositiveAndBelow (track, maxTracks) ? const_cast<Session*> (this)->trackPeaks[(size_t) track].exchange (0.0f) : 0.0f;
}

// ============================================================================
// Mezcla
// ============================================================================
void Session::prepare (int maxBlockSize)
{
    trackBuf.setSize (2, maxBlockSize);
    masterMix.setSize (2, maxBlockSize);
    busMix.setSize (2 * 16, maxBlockSize);
    gainScratch.resize ((size_t) maxBlockSize);
    midiBlock.ensureSize (4096);
    panScratch.resize ((size_t) maxBlockSize);
}

void Session::renderTrack (const Track& t, AudioBuffer<float>& out, int n, int64 start)
{
    out.clear (0, 0, n);
    out.clear (1, 0, n);
    const int64 end = start + n;
    for (auto& c : t.clips)
    {
        if (c.muted || c.audio == nullptr)
            continue;
        const auto cs = (int64) std::llround (c.start * sampleRate);
        const auto ce = (int64) std::llround (c.end() * sampleRate);
        if (ce <= start || cs >= end)
            continue;
        const auto from = std::max<int64> (start, cs);
        const auto to = std::min<int64> (end, ce);
        const auto srcOff = (int64) std::llround (c.offset * sampleRate);
        const auto& src = c.audio->buffer;
        const int srcLen = src.getNumSamples();
        const int srcCh = src.getNumChannels();
        const float baseGain = Decibels::decibelsToGain (c.gainDb);
        const bool flatVol = c.volume.points.empty();
        const bool flatPan = c.pan.points.empty();
        const float constVol = c.volume.defaultValue, constPan = c.pan.defaultValue;
        const int fadeLen = (int) (0.002 * sampleRate); // 2 ms anti-clic en los bordes del clip

        for (auto p = from; p < to; ++p)
        {
            const auto si = srcOff + (p - cs);
            if (si < 0 || si >= srcLen)
                continue;
            const double tt = (double) (p - cs) / sampleRate;
            float g = baseGain * (flatVol ? constVol : c.volume.valueAt (tt));
            const auto fromStart = p - cs, toEnd = ce - 1 - p;
            if (fromStart < fadeLen) g *= (float) fromStart / (float) fadeLen;
            if (toEnd < fadeLen)     g *= (float) toEnd / (float) fadeLen;
            const float pan = flatPan ? constPan : c.pan.valueAt (tt);
            const float l = src.getSample (0, (int) si);
            const float r = src.getSample (jmin (1, srcCh - 1), (int) si);
            const int o = (int) (p - start);
            out.getWritePointer (0)[o] += l * g * jmin (1.0f, 1.0f - pan);
            out.getWritePointer (1)[o] += r * g * jmin (1.0f, 1.0f + pan);
        }
    }
}

void Session::mixInto (AudioBuffer<float>& dest, int n, int64 start, bool realtime, bool idle)
{
    if (trackBuf.getNumSamples() < n || busMix.getNumChannels() < 2 * (int) state.buses.size())
    {
        trackBuf.setSize (2, n, false, false, true);
        masterMix.setSize (2, n, false, false, true);
        busMix.setSize (jmax (2, 2 * (int) state.buses.size()), n, false, false, true);
    }
    masterMix.clear();
    busMix.clear();
    // consola RETRACKER: cada pista entra en su tira (la consola pone volumen, paneo, mute y solo)
    const SpinLock::ScopedTryLockType conGuard (consoleLock);
    rtc::Console* con = conGuard.isLocked() ? console.load() : nullptr;
    if (con != nullptr && con->getNumChannels() <= 0) con = nullptr;
    if (con != nullptr)
    {
        if (conIn.getNumChannels() < 2 * con->getNumChannels() || conIn.getNumSamples() < n)
        {
            conIn.setSize (2 * con->getNumChannels(), jmax (n, 4096), false, false, true);
            conOut.setSize (2, jmax (n, 4096), false, false, true);
        }
        conActive.assign ((size_t) con->getNumChannels(), 0);
    }

    bool anySolo = false;
    for (auto& t : state.tracks)
        anySolo = anySolo || t.solo;
    const double tsec = (double) start / sampleRate;

    for (size_t ti = 0; ti < state.tracks.size(); ++ti)
    {
        const auto& t = state.tracks[ti];
        // Automatizacion (valores efectivos de este bloque)
        const int ai = (int) ti;
        const uint8 tb = touched[(size_t) ai].load();
        const bool readAuto = ! idle && t.autoMode != AutoMode::off && t.autoMode != AutoMode::write;
        float volDb = t.volumeDb, tpan = t.pan;
        bool tmute = t.mute;
        if (readAuto)
        {
            if (auto* l = (tb & touchVol) ? nullptr : automation::find (t.automation, AutomationLane::vol)) volDb = automation::volNormToDb (l->valueAt (tsec));
            if (auto* l = (tb & touchPan) ? nullptr : automation::find (t.automation, AutomationLane::pan)) tpan = l->valueAt (tsec) * 2.0f - 1.0f;
            if (auto* l = (tb & touchMute) ? nullptr : automation::find (t.automation, AutomationLane::mute)) tmute = l->valueAt (tsec) > 0.5f;
        }
        if (realtime) { liveVol[(size_t) ai] = volDb; livePan[(size_t) ai] = tpan; }
        if (con != nullptr && (int) ti < con->getNumChannels() && renderOnlyTrack < 0)
        {
            auto insIt2 = inserts.find (t.uid);
            TrackInsertProcessor* ins2 = insIt2 != inserts.end() && ! insIt2->second->isEmpty() ? insIt2->second.get() : nullptr;
            if (idle && ins2 == nullptr) continue;
            if (idle) trackBuf.clear(); else renderTrack (t, trackBuf, n, start);
            if (ins2 != nullptr)
            {
                if (! idle) applyFxAutomation (ins2, t.automation, t.autoMode, tb, tsec);
                if (t.midi) ins2->processWithMidi (trackBuf, n, buildMidi (ti, t, n, start, idle));
                else ins2->process (trackBuf, n);
            }
            conIn.copyFrom (2 * (int) ti, 0, trackBuf, 0, 0, n);
            conIn.copyFrom (2 * (int) ti + 1, 0, trackBuf, 1, 0, n);
            conActive[ti] = 1;
            if (realtime)
            {
                const float pk = jmax (trackBuf.getMagnitude (0, 0, n), trackBuf.getMagnitude (1, 0, n));
                if (pk > trackPeaks[ti].load()) trackPeaks[ti] = pk;
            }
            continue;
        }
        if (renderOnlyTrack >= 0 ? ((int) ti != renderOnlyTrack || tmute) : (tmute || (anySolo && ! t.solo)))
        {
            lastGain[(size_t) ai] = -1.0f;
            continue;
        }
        auto insIt = inserts.find (t.uid);
        TrackInsertProcessor* ins = insIt != inserts.end() && ! insIt->second->isEmpty() ? insIt->second.get() : nullptr;
        if (idle)
        {
            // Detenido: solo los racks con plugins producen sonido (instrumentos, colas)
            if (ins == nullptr)
                continue;
            trackBuf.clear();
        }
        else
            renderTrack (t, trackBuf, n, start);

        if (ins != nullptr)
        {
            if (! idle) applyFxAutomation (ins, t.automation, t.autoMode, tb, tsec);
            if (t.midi) ins->processWithMidi (trackBuf, n, buildMidi (ti, t, n, start, idle));
            else ins->process (trackBuf, n);
        }

        // Volumen en rampa (sin saltos al automatizar)
        const float g = Decibels::decibelsToGain (volDb, -96.0f);
        const float g0 = lastGain[(size_t) ai] < 0.0f ? g : lastGain[(size_t) ai];
        lastGain[(size_t) ai] = g;
        const float pl = jmin (1.0f, 1.0f - tpan), pr = jmin (1.0f, 1.0f + tpan);
        trackBuf.applyGainRamp (0, 0, n, g0 * pl, g * pl);
        trackBuf.applyGainRamp (1, 0, n, g0 * pr, g * pr);

        if (realtime)
        {
            const float pk = jmax (trackBuf.getMagnitude (0, 0, n), trackBuf.getMagnitude (1, 0, n));
            if (pk > trackPeaks[ti].load())
                trackPeaks[ti] = pk;
        }

        const int bus = t.output - 1;
        auto& target = isPositiveAndBelow (bus, (int) state.buses.size()) ? busMix : masterMix;
        const int base = isPositiveAndBelow (bus, (int) state.buses.size()) ? bus * 2 : 0;
        target.addFrom (base, 0, trackBuf, 0, 0, n);
        target.addFrom (base + 1, 0, trackBuf, 1, 0, n);
    }

    if (con != nullptr)
    {
        const int nc = con->getNumChannels();
        std::array<const float*, rtc::Console::maxChannels> L {}, R {};
        std::array<bool, rtc::Console::maxChannels> mono {};
        for (int c = 0; c < nc; ++c)
        {
            mono[(size_t) c] = false;
            if (conActive[(size_t) c]) { L[(size_t) c] = conIn.getReadPointer (2 * c); R[(size_t) c] = conIn.getReadPointer (2 * c + 1); }
        }
        con->process (L.data(), R.data(), mono.data(), n, conOut.getWritePointer (0), conOut.getWritePointer (1));
        masterMix.addFrom (0, 0, conOut, 0, 0, n);
        masterMix.addFrom (1, 0, conOut, 1, 0, n);
    }

    for (size_t bi = 0; bi < state.buses.size(); ++bi)
    {
        const auto& b = state.buses[bi];
        const int ai = busAutoIndex ((int) bi);
        const uint8 tb = touched[(size_t) ai].load();
        const bool readAuto = ! idle && b.autoMode != AutoMode::off && b.autoMode != AutoMode::write;
        float bvol = b.volumeDb, bpan = b.pan;
        bool bmute = b.mute;
        if (readAuto)
        {
            if (auto* l = (tb & touchVol) ? nullptr : automation::find (b.automation, AutomationLane::vol)) bvol = automation::volNormToDb (l->valueAt (tsec));
            if (auto* l = (tb & touchPan) ? nullptr : automation::find (b.automation, AutomationLane::pan)) bpan = l->valueAt (tsec) * 2.0f - 1.0f;
            if (auto* l = (tb & touchMute) ? nullptr : automation::find (b.automation, AutomationLane::mute)) bmute = l->valueAt (tsec) > 0.5f;
        }
        if (realtime) { liveVol[(size_t) ai] = bvol; livePan[(size_t) ai] = bpan; }
        if (bmute)
            continue;
        // Rack de insercion del bus
        if (auto it = inserts.find (busInsertKey ((int) bi)); it != inserts.end() && ! it->second->isEmpty())
        {
            AudioBuffer<float> view (busMix.getArrayOfWritePointers() + bi * 2, 2, n);
            if (! idle) applyFxAutomation (it->second.get(), b.automation, b.autoMode, tb, tsec);
            it->second->process (view, n);
        }
        if (realtime && bi < 16)
        {
            const float pk = jmax (busMix.getMagnitude ((int) bi * 2, 0, n), busMix.getMagnitude ((int) bi * 2 + 1, 0, n))
                             * Decibels::decibelsToGain (bvol, -96.0f);
            if (pk > busPeaks[bi].load()) busPeaks[bi] = pk;
        }
        const float g = Decibels::decibelsToGain (bvol, -96.0f);
        masterMix.addFrom (0, 0, busMix, (int) bi * 2, 0, n, g * jmin (1.0f, 1.0f - bpan));
        masterMix.addFrom (1, 0, busMix, (int) bi * 2 + 1, 0, n, g * jmin (1.0f, 1.0f + bpan));
    }

    // Rack de insercion del maestro (antes del fader, como un insert de Pro Tools)
    const uint8 mtb = touched[(size_t) masterAutoIndex].load();
    if (auto it = inserts.find (masterInsertKey); it != inserts.end() && ! it->second->isEmpty())
    {
        if (! idle) applyFxAutomation (it->second.get(), state.masterAutomation, state.masterAutoMode, mtb, tsec);
        it->second->process (masterMix, n);
    }
    float masterDb = state.masterDb;
    if (! idle && state.masterAutoMode != AutoMode::off && state.masterAutoMode != AutoMode::write && (mtb & touchVol) == 0)
        if (auto* l = automation::find (state.masterAutomation, AutomationLane::vol))
            masterDb = automation::volNormToDb (l->valueAt (tsec));
    if (realtime) liveVol[(size_t) masterAutoIndex] = masterDb;
    const float mg = Decibels::decibelsToGain (masterDb, -96.0f);
    if (realtime)
        for (int ch = 0; ch < 2; ++ch)
        {
            const float pk = masterMix.getMagnitude (ch, 0, n) * mg;
            if (pk > masterPeaks[(size_t) ch].load()) masterPeaks[(size_t) ch] = pk;
        }
    if (realtime)
    {
        int at = scopePos.load(std::memory_order_relaxed); const float* l = masterMix.getReadPointer (0); const float* r = masterMix.getReadPointer (1);
        for (int i = 0; i < n; ++i) { scope[(size_t) at].store ((l[i] + r[i]) * 0.5f * mg, std::memory_order_relaxed); at = (at + 1) & 1023; }
        scopePos = at;
    }
    if (dest.getNumChannels() == 1)
    {
        dest.copyFrom (0, 0, masterMix, 0, 0, n);
        dest.addFrom (0, 0, masterMix, 1, 0, n);
        dest.applyGain (0, 0, n, mg * 0.5f);
    }
    else
        for (int ch = 0; ch < dest.getNumChannels(); ++ch)
        {
            dest.copyFrom (ch, 0, masterMix, jmin (ch, 1), 0, n);
            dest.applyGain (ch, 0, n, mg);
        }
}

const MidiBuffer& Session::buildMidi (size_t ti, const Track& t, int n, int64 start, bool idle)
{
    midiBlock.clear();
    if (ti >= (size_t) maxTracks)
        return midiBlock;
    auto& sounding = midiSounding[ti];
    auto& next = midiNextPos[ti];
    const bool jumped = idle || next != start;
    if (sounding && jumped)
    {
        // parada, salto o vuelta del bucle: nada se queda colgado
        midiBlock.addEvent (MidiMessage::controllerEvent (1, 64, 0), 0);
        midiBlock.addEvent (MidiMessage::allNotesOff (1), 0);
        sounding = false;
    }
    if (idle)
        return midiBlock;
    for (auto& c : t.clips)
        if (! c.muted && c.midi != nullptr)
            midiclip::collectEvents (*c.midi, c.start, c.offset, c.length, sampleRate, start, n, midiBlock);
    next = start + n;
    sounding = true;
    return midiBlock;
}

void Session::renderBlock (AudioBuffer<float>& dest, int numSamples, int64 startSample)
{
    const ScopedTryLock sl (lock);
    if (! sl.isLocked())
    {
        dest.clear (0, numSamples);
        return;
    }
    mixInto (dest, numSamples, startSample, true);
}

void Session::renderIdle (AudioBuffer<float>& dest, int numSamples)
{
    const ScopedTryLock sl (lock);
    if (! sl.isLocked())
    {
        dest.clear (0, numSamples);
        return;
    }
    mixInto (dest, numSamples, 0, true, true);
}

void Session::prepareInserts (double deviceRate, int blockSize)
{
    const ScopedLock sl (lock);
    for (auto& [uid, p] : inserts)
        if (p != nullptr)
            p->prepare (deviceRate, blockSize);
}

AudioBuffer<float> Session::renderOffline (double startSec, double endSec, const std::function<bool (double)>& progress)
{
    const auto s0 = (int64) (startSec * sampleRate);
    const auto s1 = (int64) (endSec * sampleRate);
    const int total = (int) std::max<int64> (0, s1 - s0);
    AudioBuffer<float> out (2, total);
    const int block = 4096;
    AudioBuffer<float> tmp (2, block);
    const ScopedLock sl (lock);
    prepare (block);
    lastGain.fill (-1.0f);
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = jmin (block, total - pos);
        mixInto (tmp, n, s0 + pos, false);
        out.copyFrom (0, pos, tmp, 0, 0, n);
        out.copyFrom (1, pos, tmp, 1, 0, n);
        if (progress && (pos / block) % 16 == 0 && ! progress ((double) pos / jmax (1, total)))
            return {};
    }
    return out;
}

AudioBuffer<float> Session::renderTrackOffline (int trackIndex, double startSec, double endSec, const std::function<bool (double)>& progress)
{
    const ScopedLock sl (lock);
    renderOnlyTrack = trackIndex;
    auto out = renderOffline (startSec, endSec, progress);
    renderOnlyTrack = -1;
    return out;
}

// ============================================================================
// Proyecto (.sclp)
// ============================================================================
namespace
{
    void writeEnvelope (XmlElement& parent, const char* tag, const Envelope& e)
    {
        if (e.points.empty())
            return;
        auto* x = parent.createNewChildElement (tag);
        for (auto& p : e.points)
        {
            auto* pt = x->createNewChildElement ("P");
            pt->setAttribute ("t", p.time);
            pt->setAttribute ("v", (double) p.value);
        }
    }

    void readEnvelope (const XmlElement& parent, const char* tag, Envelope& e)
    {
        if (auto* x = parent.getChildByName (tag))
            for (auto* pt : x->getChildIterator())
                e.points.push_back ({ pt->getDoubleAttribute ("t"), (float) pt->getDoubleAttribute ("v") });
    }

    void writeAutomationXml (XmlElement& parent, const std::vector<AutomationLane>& lanes, AutoMode mode)
    {
        parent.setAttribute ("autoMode", (int) mode);
        for (auto& l : lanes)
        {
            if (l.points.empty()) continue;
            auto* x = parent.createNewChildElement ("AUTO");
            x->setAttribute ("target", l.target);
            String pts;
            for (auto& p : l.points) pts << String (p.time, 5) << "," << String (p.value, 5) << ";";
            x->setAttribute ("points", pts);
        }
    }

    void readAutomationXml (const XmlElement& parent, std::vector<AutomationLane>& lanes, AutoMode& mode)
    {
        mode = (AutoMode) jlimit (0, 4, parent.getIntAttribute ("autoMode", 1));
        for (auto* x : parent.getChildWithTagNameIterator ("AUTO"))
        {
            AutomationLane l;
            l.target = x->getStringAttribute ("target");
            l.parseTarget();
            StringArray items;
            items.addTokens (x->getStringAttribute ("points"), ";", {});
            for (auto& it : items)
                if (it.contains (","))
                    l.points.push_back ({ it.upToFirstOccurrenceOf (",", false, false).getDoubleValue(),
                                          (float) it.fromFirstOccurrenceOf (",", false, false).getDoubleValue() });
            lanes.push_back (l);
        }
    }
}

bool Session::saveProject (const File& f, String& error)
{
    const auto audioDir = f.getSiblingFile (f.getFileNameWithoutExtension() + "_audio");
    std::map<ClipAudio*, File> written;

    XmlElement root ("SYNTRICLONE_SESSION");
    root.setAttribute ("version", 1);
    root.setAttribute ("sampleRate", sampleRate);
    root.setAttribute ("masterDb", (double) state.masterDb);
    root.setAttribute ("bpm", state.bpm);
    for (auto& b : state.buses)
    {
        auto* x = root.createNewChildElement ("BUS");
        x->setAttribute ("name", b.name);
        x->setAttribute ("vol", (double) b.volumeDb);
        x->setAttribute ("pan", (double) b.pan);
        x->setAttribute ("mute", b.mute);
        if (b.pluginState.isNotEmpty())
            x->setAttribute ("plugins", b.pluginState);
        writeAutomationXml (*x, b.automation, b.autoMode);
    }
    {
        auto* m = root.createNewChildElement ("MASTER_AUTOMATION");
        writeAutomationXml (*m, state.masterAutomation, state.masterAutoMode);
    }
    if (state.masterPluginState.isNotEmpty())
        root.setAttribute ("masterPlugins", state.masterPluginState);
    for (auto& t : state.tracks)
    {
        auto* x = root.createNewChildElement ("TRACK");
        x->setAttribute ("name", t.name);
        x->setAttribute ("vol", (double) t.volumeDb);
        x->setAttribute ("pan", (double) t.pan);
        x->setAttribute ("mute", t.mute);
        x->setAttribute ("solo", t.solo);
        x->setAttribute ("output", t.output);
        x->setAttribute ("input", t.inputPair);
        x->setAttribute ("colour", String::toHexString ((int) t.colour));
        if (t.midi) x->setAttribute ("midi", true);
        if (t.pluginState.isNotEmpty())
            x->setAttribute ("plugins", t.pluginState);
        writeAutomationXml (*x, t.automation, t.autoMode);
        for (auto& c : t.clips)
        {
            if (c.midi != nullptr)
            {
                auto* mx = x->createNewChildElement ("MIDICLIP");
                mx->setAttribute ("name", c.midi->name);
                mx->setAttribute ("start", c.start);
                mx->setAttribute ("offset", c.offset);
                mx->setAttribute ("length", c.length);
                mx->setAttribute ("muted", c.muted);
                mx->setAttribute ("notes", midiclip::toString (*c.midi));
                continue;
            }
            if (c.audio == nullptr)
                continue;
            File src = c.audio->file;
            if (src == File() || ! src.existsAsFile())
            {
                auto it = written.find (c.audio.get());
                if (it == written.end())
                {
                    audioDir.createDirectory();
                    src = audioDir.getNonexistentChildFile (File::createLegalFileName (c.audio->name.isNotEmpty() ? c.audio->name : "clip"), ".wav", false);
                    WavAudioFormat wav;
                    std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (src);
                    auto w = wav.createWriterFor (os, AudioFormatWriterOptions{}.withSampleRate (sampleRate)
                                                         .withNumChannels (c.audio->buffer.getNumChannels())
                                                         .withBitsPerSample (32)
                                                         .withSampleFormat (AudioFormatWriterOptions::SampleFormat::floatingPoint));
                    if (w == nullptr || ! w->writeFromAudioSampleBuffer (c.audio->buffer, 0, c.audio->buffer.getNumSamples()))
                    {
                        error = "No se pudo escribir el audio del clip en " + src.getFullPathName();
                        return false;
                    }
                    written[c.audio.get()] = src;
                    c.audio->file = src;
                }
                else
                    src = it->second;
            }
            auto* cx = x->createNewChildElement ("CLIP");
            cx->setAttribute ("file", src.isAChildOf (f.getParentDirectory()) ? src.getRelativePathFrom (f.getParentDirectory()) : src.getFullPathName());
            cx->setAttribute ("name", c.audio->name);
            cx->setAttribute ("start", c.start);
            cx->setAttribute ("offset", c.offset);
            cx->setAttribute ("length", c.length);
            cx->setAttribute ("gain", (double) c.gainDb);
            cx->setAttribute ("muted", c.muted);
            writeEnvelope (*cx, "VOLUME", c.volume);
            writeEnvelope (*cx, "PAN", c.pan);
        }
    }
    if (! root.writeTo (f))
    {
        error = "No se pudo guardar " + f.getFullPathName();
        return false;
    }
    projectFile = f;
    changed = false;
    sendChangeMessage();
    return true;
}

bool Session::loadProject (const File& f, AudioFormatManager& fm, String& error)
{
    auto root = XmlDocument::parse (f);
    if (root == nullptr || ! root->hasTagName ("SYNTRICLONE_SESSION"))
    {
        error = "No es un proyecto de XStudio Suite: " + f.getFileName();
        return false;
    }
    SessionState s;
    s.masterDb = (float) root->getDoubleAttribute ("masterDb");
    s.bpm = jlimit (20.0, 400.0, root->getDoubleAttribute ("bpm", 120.0));
    const double sr = root->getDoubleAttribute ("sampleRate", 44100.0);
    {
        const ScopedLock sl (lock);
        sampleRate = sr;
    }
    std::map<String, std::shared_ptr<ClipAudio>> cache;
    StringArray missing;

    for (auto* x : root->getChildWithTagNameIterator ("BUS"))
    {
        Bus b;
        b.name = x->getStringAttribute ("name");
        b.volumeDb = (float) x->getDoubleAttribute ("vol");
        b.pan = (float) x->getDoubleAttribute ("pan");
        b.mute = x->getBoolAttribute ("mute");
        b.pluginState = x->getStringAttribute ("plugins");
        readAutomationXml (*x, b.automation, b.autoMode);
        s.buses.push_back (b);
    }
    s.masterPluginState = root->getStringAttribute ("masterPlugins");
    if (auto* m = root->getChildByName ("MASTER_AUTOMATION"))
        readAutomationXml (*m, s.masterAutomation, s.masterAutoMode);

    for (auto* x : root->getChildWithTagNameIterator ("TRACK"))
    {
        Track t;
        t.uid = nextTrackUid();
        t.name = x->getStringAttribute ("name");
        t.volumeDb = (float) x->getDoubleAttribute ("vol");
        t.pan = (float) x->getDoubleAttribute ("pan");
        t.mute = x->getBoolAttribute ("mute");
        t.solo = x->getBoolAttribute ("solo");
        t.output = x->getIntAttribute ("output");
        t.inputPair = x->getIntAttribute ("input", -1);
        t.colour = (uint32) x->getStringAttribute ("colour", "ff00ff66").getHexValue32();
        t.pluginState = x->getStringAttribute ("plugins");
        t.midi = x->getBoolAttribute ("midi");
        readAutomationXml (*x, t.automation, t.autoMode);
        for (auto* mx : x->getChildWithTagNameIterator ("MIDICLIP"))
        {
            auto data = midiclip::fromString (mx->getStringAttribute ("notes"));
            data->name = mx->getStringAttribute ("name");
            Clip c;
            c.id = nextClipId();
            c.midi = data;
            c.start = mx->getDoubleAttribute ("start");
            c.offset = mx->getDoubleAttribute ("offset");
            c.length = jmax (0.01, mx->getDoubleAttribute ("length", 1.0));
            c.muted = mx->getBoolAttribute ("muted");
            t.clips.push_back (c);
        }
        for (auto* cx : x->getChildWithTagNameIterator ("CLIP"))
        {
            const auto path = cx->getStringAttribute ("file");
            const auto file = f.getParentDirectory().getChildFile (path);
            auto& audio = cache[file.getFullPathName()];
            if (audio == nullptr)
            {
                String err;
                audio = file.existsAsFile() ? importAudio (file, fm, err) : nullptr;
                if (audio == nullptr)
                {
                    missing.add (file.getFullPathName());
                    continue;
                }
            }
            Clip c;
            c.id = nextClipId();
            c.audio = audio;
            c.start = cx->getDoubleAttribute ("start");
            c.offset = cx->getDoubleAttribute ("offset");
            c.length = cx->getDoubleAttribute ("length");
            c.gainDb = (float) cx->getDoubleAttribute ("gain");
            c.muted = cx->getBoolAttribute ("muted");
            readEnvelope (*cx, "VOLUME", c.volume);
            readEnvelope (*cx, "PAN", c.pan);
            t.clips.push_back (c);
        }
        s.tracks.push_back (t);
    }
    if (s.tracks.empty())
    {
        Track t;
        t.uid = nextTrackUid();
        t.name = "Pista 1";
        s.tracks.push_back (t);
    }
    clearInsertProcessors();
    setStateInternal (s);
    undo.clearUndoHistory();
    projectFile = f;
    changed = false;
    cursor = selStart = selEnd = 0.0;
    if (! missing.isEmpty())
        error = "Faltan archivos de audio:\n" + missing.joinIntoString ("\n");
    sendChangeMessage();
    return true;
}
}
