#include "core/Session.h"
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

    bool anySolo = false;
    for (auto& t : state.tracks)
        anySolo = anySolo || t.solo;

    for (size_t ti = 0; ti < state.tracks.size(); ++ti)
    {
        const auto& t = state.tracks[ti];
        if (t.mute || (anySolo && ! t.solo))
            continue;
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
            ins->process (trackBuf, n);

        const float g = Decibels::decibelsToGain (t.volumeDb, -96.0f);
        const float gl = g * jmin (1.0f, 1.0f - t.pan), gr = g * jmin (1.0f, 1.0f + t.pan);
        trackBuf.applyGain (0, 0, n, gl);
        trackBuf.applyGain (1, 0, n, gr);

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

    for (size_t bi = 0; bi < state.buses.size(); ++bi)
    {
        const auto& b = state.buses[bi];
        if (b.mute)
            continue;
        // Rack de insercion del bus
        if (auto it = inserts.find (busInsertKey ((int) bi)); it != inserts.end() && ! it->second->isEmpty())
        {
            AudioBuffer<float> view (busMix.getArrayOfWritePointers() + bi * 2, 2, n);
            it->second->process (view, n);
        }
        if (realtime && bi < 16)
        {
            const float pk = jmax (busMix.getMagnitude ((int) bi * 2, 0, n), busMix.getMagnitude ((int) bi * 2 + 1, 0, n))
                             * Decibels::decibelsToGain (b.volumeDb, -96.0f);
            if (pk > busPeaks[bi].load()) busPeaks[bi] = pk;
        }
        const float g = Decibels::decibelsToGain (b.volumeDb, -96.0f);
        masterMix.addFrom (0, 0, busMix, (int) bi * 2, 0, n, g * jmin (1.0f, 1.0f - b.pan));
        masterMix.addFrom (1, 0, busMix, (int) bi * 2 + 1, 0, n, g * jmin (1.0f, 1.0f + b.pan));
    }

    // Rack de insercion del maestro (antes del fader, como un insert de Pro Tools)
    if (auto it = inserts.find (masterInsertKey); it != inserts.end() && ! it->second->isEmpty())
        it->second->process (masterMix, n);
    const float mg = Decibels::decibelsToGain (state.masterDb, -96.0f);
    if (realtime)
        for (int ch = 0; ch < 2; ++ch)
        {
            const float pk = masterMix.getMagnitude (ch, 0, n) * mg;
            if (pk > masterPeaks[(size_t) ch].load()) masterPeaks[(size_t) ch] = pk;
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
}

bool Session::saveProject (const File& f, String& error)
{
    const auto audioDir = f.getSiblingFile (f.getFileNameWithoutExtension() + "_audio");
    std::map<ClipAudio*, File> written;

    XmlElement root ("SYNTRICLONE_SESSION");
    root.setAttribute ("version", 1);
    root.setAttribute ("sampleRate", sampleRate);
    root.setAttribute ("masterDb", (double) state.masterDb);
    for (auto& b : state.buses)
    {
        auto* x = root.createNewChildElement ("BUS");
        x->setAttribute ("name", b.name);
        x->setAttribute ("vol", (double) b.volumeDb);
        x->setAttribute ("pan", (double) b.pan);
        x->setAttribute ("mute", b.mute);
        if (b.pluginState.isNotEmpty())
            x->setAttribute ("plugins", b.pluginState);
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
        if (t.pluginState.isNotEmpty())
            x->setAttribute ("plugins", t.pluginState);
        for (auto& c : t.clips)
        {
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
        error = "No es un proyecto de SyntriClone Pro: " + f.getFileName();
        return false;
    }
    SessionState s;
    s.masterDb = (float) root->getDoubleAttribute ("masterDb");
    const double sr = root->getDoubleAttribute ("sampleRate", 44100.0);
    {
        const ScopedLock sl (lock);
        sampleRate = sr;
    }
    std::map<String, std::shared_ptr<ClipAudio>> cache;
    StringArray missing;

    for (auto* x : root->getChildWithTagNameIterator ("BUS"))
        s.buses.push_back ({ x->getStringAttribute ("name"), (float) x->getDoubleAttribute ("vol"), (float) x->getDoubleAttribute ("pan"), x->getBoolAttribute ("mute"), x->getStringAttribute ("plugins") });
    s.masterPluginState = root->getStringAttribute ("masterPlugins");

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
