#include "ui/xtraker/XtrakerSession.h"
#include "core/XtrakerEngine.h"

namespace syntri::xtk
{
using namespace juce;

namespace
{
    const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    File toFile (const var& v) { return v.toString().isNotEmpty() ? File (v.toString()) : File(); }
    String rel (const File& f, const File& dir) { return f == File() ? String() : (f.isAChildOf (dir) ? f.getRelativePathFrom (dir) : f.getFullPathName()); }
    File unrel (const var& v, const File& dir)
    {
        const auto s = v.toString();
        if (s.isEmpty()) return {};
        return File::isAbsolutePath (s) ? File (s) : dir.getChildFile (s);
    }
}

bool Stem::hasFx() const
{
    if (auto* a = fx.getArray())
        for (auto& f : *a)
            if ((bool) f.getProperty ("enabled", true)) return true;
    return false;
}

double Session::bpm() const
{
    const double b = analysis["tempo"]["bpm"];
    return b > 20.0 ? b : 0.0;
}

String Session::keyName() const
{
    const auto& k = analysis["key"];
    if (! k.isObject()) return {};
    return k["tonic"].toString() + (k["mode"].toString() == "minor" ? " menor" : k["mode"].toString() == "major" ? " mayor" : " " + k["mode"].toString());
}

int Session::keyTonicPc() const
{
    const auto& k = analysis["key"];
    if (k.hasProperty ("tonicPc")) return (int) k["tonicPc"];
    const auto t = k["tonic"].toString();
    for (int i = 0; i < 12; ++i) if (t == noteNames[i]) return i;
    return 0;
}

Array<var> Session::keyScale() const
{
    Array<var> out;
    if (auto* a = analysis["key"]["scale"].getArray()) out = *a;
    if (out.isEmpty()) for (int v : { 0, 2, 4, 5, 7, 9, 11 }) out.add (v);
    return out;
}

var Session::layers (bool withFx, bool useCurrent) const
{
    Array<var> arr;
    for (auto& s : stems)
    {
        auto* o = new DynamicObject();
        o->setProperty ("id", s.id);
        o->setProperty ("name", s.name);
        o->setProperty ("kind", s.kind);
        o->setProperty ("path", (useCurrent && s.current.existsAsFile() ? s.current : s.original).getFullPathName());
        o->setProperty ("fx", withFx ? s.fx : var (Array<var>()));
        o->setProperty ("volume", s.volumeDb);
        o->setProperty ("pan", s.pan);
        o->setProperty ("mute", s.mute);
        o->setProperty ("solo", s.solo);
        arr.add (var (o));
    }
    return arr;
}

var Session::midiTracks (bool onlyUnmuted) const
{
    Array<var> arr;
    for (auto& s : stems)
    {
        if (! s.notes.isArray() || s.notes.size() == 0) continue;
        if (onlyUnmuted && s.mute) continue;
        auto* o = new DynamicObject();
        o->setProperty ("id", s.id);
        o->setProperty ("name", s.name);
        o->setProperty ("kind", s.kind);
        o->setProperty ("notes", s.notes);
        arr.add (var (o));
    }
    return arr;
}

bool Session::save() const
{
    if (dir == File()) return false;
    auto* root = new DynamicObject();
    root->setProperty ("format", "xstudio-xtraker-1");
    root->setProperty ("song", songName);
    root->setProperty ("source", source.getFullPathName());
    root->setProperty ("mix", rel (mix, dir));
    root->setProperty ("preset", preset);
    root->setProperty ("sr", sampleRate);
    root->setProperty ("duration", duration);
    root->setProperty ("analysis", analysis);
    root->setProperty ("masterFx", masterFx);
    root->setProperty ("masterDb", masterDb);
    Array<var> st;
    for (auto& s : stems)
    {
        auto* o = new DynamicObject();
        o->setProperty ("id", s.id);
        o->setProperty ("name", s.name);
        o->setProperty ("kind", s.kind);
        o->setProperty ("original", rel (s.original, dir));
        o->setProperty ("current", rel (s.current, dir));
        o->setProperty ("printed", rel (s.printed, dir));
        o->setProperty ("volume", s.volumeDb);
        o->setProperty ("pan", s.pan);
        o->setProperty ("mute", s.mute);
        o->setProperty ("solo", s.solo);
        o->setProperty ("colour", s.colour.toString());
        o->setProperty ("fx", s.fx);
        o->setProperty ("rmsDb", s.rmsDb);
        if (s.notes.isArray())
        {
            // las notas pueden ser muchas: van a su propio archivo
            const auto nf = dir.getChildFile ("notes").getChildFile (s.id + ".json");
            nf.getParentDirectory().createDirectory();
            nf.replaceWithText (JSON::toString (s.notes, true));
            o->setProperty ("notesFile", rel (nf, dir));
        }
        st.add (var (o));
    }
    root->setProperty ("stems", st);
    return dir.getChildFile ("session.json").replaceWithText (JSON::toString (var (root)));
}

bool Session::load (const File& d, Session& out)
{
    const auto j = JSON::parse (d.getChildFile ("session.json"));
    if (! j.isObject() || ! j["stems"].isArray()) return false;
    Session s;
    s.dir = d;
    s.songName = j["song"].toString();
    s.source = toFile (j["source"]);
    s.mix = unrel (j["mix"], d);
    s.preset = j["preset"].toString();
    s.sampleRate = j.getProperty ("sr", 44100.0);
    s.duration = j.getProperty ("duration", 0.0);
    s.analysis = j["analysis"];
    if (j["masterFx"].isArray()) s.masterFx = j["masterFx"];
    s.masterDb = (float) (double) j.getProperty ("masterDb", 0.0);
    int idx = 0;
    for (auto& o : *j["stems"].getArray())
    {
        Stem st;
        st.id = o["id"].toString();
        st.name = o["name"].toString();
        st.kind = o["kind"].toString();
        st.original = unrel (o["original"], d);
        st.current = unrel (o["current"], d);
        st.printed = unrel (o["printed"], d);
        st.volumeDb = (float) (double) o.getProperty ("volume", 0.0);
        st.pan = (float) (double) o.getProperty ("pan", 0.0);
        st.mute = o["mute"];
        st.solo = o["solo"];
        st.colour = o["colour"].toString().isNotEmpty() ? Colour::fromString (o["colour"].toString()) : colourFor (st.id, idx);
        if (o["fx"].isArray()) st.fx = o["fx"];
        st.rmsDb = (float) (double) o.getProperty ("rmsDb", -90.0);
        if (o["notesFile"].toString().isNotEmpty())
        {
            const auto nv = JSON::parse (unrel (o["notesFile"], d));
            if (nv.isArray()) st.notes = nv;
        }
        if (! st.original.existsAsFile()) continue;
        if (! st.current.existsAsFile()) st.current = st.original;
        s.stems.push_back (st);
        ++idx;
    }
    out = std::move (s);
    return ! out.stems.empty();
}

Session Session::fromSeparation (const var& r, const File& d, const File& src)
{
    Session s;
    s.dir = d;
    s.source = src;
    s.songName = src.getFileNameWithoutExtension();
    s.mix = toFile (r["mix"]);
    s.preset = r["preset"].toString();
    s.sampleRate = r.getProperty ("sr", 44100.0);
    s.duration = r.getProperty ("duration", 0.0);
    int idx = 0;
    if (auto* a = r["stems"].getArray())
        for (auto& o : *a)
        {
            Stem st;
            st.id = o["id"].toString();
            st.name = o["name"].toString();
            st.kind = o["kind"].toString();
            st.original = st.current = toFile (o["path"]);
            st.rmsDb = (float) (double) o.getProperty ("rmsDb", -90.0);
            st.colour = colourFor (st.id, idx++);
            // los stems casi vacios (p. ej. sin guitarra) empiezan silenciados
            st.mute = st.rmsDb < -60.0f;
            s.stems.push_back (st);
        }
    return s;
}

Colour Session::colourFor (const String& id, int index)
{
    static const std::map<String, uint32> fixed {
        { "vocals", 0xffff5ea8 }, { "lead_vocals", 0xffff5ea8 }, { "backing_vocals", 0xffd77bff }, { "vocal_reverb", 0xffa78bfa },
        { "vocal_noise", 0xff8b95a7 }, { "drums", 0xffffb020 }, { "kick", 0xffff7a1a }, { "snare", 0xffffc23d }, { "toms", 0xffe0a040 },
        { "cymbals", 0xfffff07a }, { "bass", 0xff3dd6ff }, { "guitar", 0xff7dff8a }, { "piano", 0xff6c9bff }, { "other", 0xffb0f070 } };
    if (auto it = fixed.find (id); it != fixed.end()) return Colour (it->second);
    return Colour::fromHSV (std::fmod (index * 0.137f, 1.0f), 0.6f, 0.95f, 1.0f);
}

Array<File> Session::recentSessions()
{
    auto arr = Engine::workDir().getChildFile ("sesiones").findChildFiles (File::findDirectories, false);
    Array<File> out;
    for (auto& d : arr) if (d.getChildFile ("session.json").existsAsFile()) out.add (d);
    std::sort (out.begin(), out.end(), [] (const File& a, const File& b) {
        return a.getChildFile ("session.json").getLastModificationTime() > b.getChildFile ("session.json").getLastModificationTime(); });
    return out;
}

// ============================================================================
std::vector<float> computePeaks (const File& f, int bins)
{
    std::vector<float> out ((size_t) jmax (1, bins), 0.0f);
    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr || r->lengthInSamples <= 0) return out;
    const int64 n = r->lengthInSamples;
    AudioBuffer<float> b ((int) jlimit (1u, 2u, r->numChannels), 65536);
    int64 at = 0;
    while (at < n)
    {
        const int chunk = (int) std::min<int64> (65536, n - at);
        r->read (&b, 0, chunk, at, true, true);
        for (int i = 0; i < chunk; i += 32)
        {
            const int bin = (int) std::min<int64> (bins - 1, (at + i) * bins / n);
            float m = 0;
            for (int c = 0; c < b.getNumChannels(); ++c) m = jmax (m, std::abs (b.getSample (c, i)));
            out[(size_t) bin] = jmax (out[(size_t) bin], m);
        }
        at += chunk;
    }
    return out;
}

// ============================================================================
StemPlayer::StemPlayer() = default;
StemPlayer::~StemPlayer()
{
    // las cargas en curso terminan antes de destruir el reproductor
    generation += 1000;
    pool->removeAllJobs (true, 20000);
}

bool StemPlayer::isMonoBuffer (const std::shared_ptr<AudioBuffer<float>>& b)
{
    if (b == nullptr || b->getNumChannels() < 2) return true;
    const float* l = b->getReadPointer (0); const float* r = b->getReadPointer (1);
    for (int i = 0; i < b->getNumSamples(); ++i) if (std::abs (l[i] - r[i]) > 1.0e-6f) return false;
    return true;
}

std::shared_ptr<AudioBuffer<float>> StemPlayer::cached (const File& f, double r)
{
    const String key = f.getFullPathName() + "|" + String (f.getLastModificationTime().toMilliseconds()) + "|" + String (f.getSize()) + "|" + String (r, 1);
    {
        std::lock_guard<std::mutex> g (cacheLock);
        if (auto it = cache.find (key); it != cache.end()) return it->second;
    }
    auto b = loadResampled (f, r);
    if (b != nullptr)
    {
        std::lock_guard<std::mutex> g (cacheLock);
        // la cache solo guarda lo que esta en uso: se limpia si crece mucho
        if (cache.size() > 48) cache.clear();
        cache[key] = b;
    }
    return b;
}

void StemPlayer::install (std::array<std::shared_ptr<AudioBuffer<float>>, maxStems>& loaded, int total, int n, double deviceRate)
{
    std::array<bool, maxStems> mono {};
    for (int i = 0; i < total; ++i) mono[(size_t) i] = isMonoBuffer (loaded[(size_t) i]);
    {
        const SpinLock::ScopedLockType sl (swapLock);
        for (int i = 0; i < maxStems; ++i) { slots[(size_t) i].audio = i < total ? loaded[(size_t) i] : nullptr; monoSlot[(size_t) i] = i < total && mono[(size_t) i]; }
        count = total;
        stemCount = n;
        rate = deviceRate > 0 ? deviceRate : 44100.0;
        scratch.setSize (2 * maxStems, 2048);
        conOut.setSize (2, 2048);
        if (auto* c = console.load())
        {
            c->prepare (rate.load(), 2048);
            c->setNumChannels (total);
        }
    }
    recomputeLength();
}

bool StemPlayer::runInsert (int i, const float*& l, const float*& r, int n)
{
    auto* ins = inserts[(size_t) i].load();
    if (ins == nullptr || ins->isEmpty() || l == nullptr || n > scratch.getNumSamples() || 2 * i + 1 >= scratch.getNumChannels()) return false;
    float* sl = scratch.getWritePointer (2 * i); float* sr = scratch.getWritePointer (2 * i + 1);
    if (l != sl) FloatVectorOperations::copy (sl, l, n);
    if (r != sr) FloatVectorOperations::copy (sr, r, n);
    float* chans[2] = { sl, sr };
    AudioBuffer<float> v (chans, 2, n);
    ins->process (v, n);
    l = sl; r = sr;
    return true;
}

void StemPlayer::loadAsync (const Session& s, double deviceRate, std::function<void()> onLoaded)
{
    // lista de archivos (el hilo de fondo no toca la sesion)
    auto files = std::make_shared<Array<File>>();
    const int n = jmin (maxStems - 1, (int) s.stems.size());
    for (int i = 0; i < n; ++i) files->add (s.stems[(size_t) i].playing());
    if (s.source.existsAsFile()) files->add (s.source);
    const int gen = ++generation;
    ++loadingJobs;
    // ganancias / mute / solo se aplican ya (no dependen del audio)
    syncMix (s);
    pool->addJob ([this, files, n, deviceRate, gen, onLoaded] {
        std::array<std::shared_ptr<AudioBuffer<float>>, maxStems> loaded;
        // varios stems a la vez: lectura + remuestreo en paralelo
        const int total = jmin (maxStems, files->size());
        std::vector<std::thread> workers;
        std::atomic<int> next { 0 };
        const int threads = jlimit (1, 4, (int) std::thread::hardware_concurrency() - 1);
        for (int t = 0; t < threads; ++t)
            workers.emplace_back ([&] {
                for (int i; (i = next++) < total;)
                    if (generation.load() == gen) loaded[(size_t) i] = cached ((*files)[i], deviceRate);
            });
        for (auto& w : workers) w.join();
        if (generation.load() == gen)
        {
            install (loaded, total, n, deviceRate);
        }
        --loadingJobs;
        if (generation.load() == gen && onLoaded) MessageManager::callAsync (onLoaded);
    });
}

void StemPlayer::reloadStemAsync (int i, const File& f, double deviceRate, std::function<void()> onLoaded)
{
    if (! isPositiveAndBelow (i, maxStems)) return;
    ++loadingJobs;
    const int gen = generation.load();
    pool->addJob ([this, i, f, deviceRate, onLoaded, gen] {
        auto a = cached (f, deviceRate);
        const bool mono = isMonoBuffer (a);
        if (generation.load() == gen)
        {
            {
                const SpinLock::ScopedLockType sl (swapLock);
                slots[(size_t) i].audio = a;
                monoSlot[(size_t) i] = mono;
            }
            recomputeLength();
        }
        --loadingJobs;
        if (generation.load() == gen && onLoaded) MessageManager::callAsync (onLoaded);
    });
}

std::shared_ptr<AudioBuffer<float>> StemPlayer::loadResampled (const File& f, double target)
{
    AudioBuffer<float> b;
    double sr = 44100.0;
    if (! readAudio (f, b, sr)) return {};
    if (b.getNumChannels() == 1) { b.setSize (2, b.getNumSamples(), true); b.copyFrom (1, 0, b, 0, 0, b.getNumSamples()); }
    if (target <= 0 || std::abs (sr - target) < 0.5) return std::make_shared<AudioBuffer<float>> (std::move (b));
    // remuestreo de alta calidad (sinc con ventana), una sola vez al cargar
    const double ratio = sr / target;
    const int outLen = (int) std::ceil (b.getNumSamples() / ratio);
    auto out = std::make_shared<AudioBuffer<float>> (2, outLen);
    for (int c = 0; c < 2; ++c)
    {
        WindowedSincInterpolator interp;
        interp.process (ratio, b.getReadPointer (c), out->getWritePointer (c), outLen, b.getNumSamples(), 0);
    }
    return out;
}

void StemPlayer::load (const Session& s, double deviceRate)
{
    std::array<std::shared_ptr<AudioBuffer<float>>, maxStems> loaded;
    const int n = jmin (maxStems - 1, (int) s.stems.size());
    for (int i = 0; i < n; ++i) loaded[(size_t) i] = loadResampled (s.stems[(size_t) i].playing(), deviceRate);
    // la cancion original como ultimo canal (referencia, silenciada en la consola)
    int total = n;
    if (s.source.existsAsFile())
        if (auto o = loadResampled (s.source, deviceRate)) loaded[(size_t) total++] = o;
    auto isMonoBuf = [] (const std::shared_ptr<AudioBuffer<float>>& b) {
        if (b == nullptr || b->getNumChannels() < 2) return true;
        const float* l = b->getReadPointer (0); const float* r = b->getReadPointer (1);
        for (int i = 0; i < b->getNumSamples(); ++i) if (std::abs (l[i] - r[i]) > 1.0e-6f) return false;
        return true;
    };
    {
        const SpinLock::ScopedLockType sl (swapLock);
        for (int i = 0; i < maxStems; ++i) { slots[(size_t) i].audio = i < total ? loaded[(size_t) i] : nullptr; monoSlot[(size_t) i] = i < total && isMonoBuf (loaded[(size_t) i]); }
        count = total;
        stemCount = n;
        rate = deviceRate > 0 ? deviceRate : 44100.0;
        scratch.setSize (2 * maxStems, 2048);
        conOut.setSize (2, 2048);
        if (auto* c = console.load())
        {
            c->prepare (rate.load(), 2048);
            c->setNumChannels (total);
        }
    }
    recomputeLength();
    syncMix (s);
}

void StemPlayer::reloadStem (int i, const File& f, double deviceRate)
{
    if (! isPositiveAndBelow (i, maxStems)) return;
    auto a = loadResampled (f, deviceRate);
    bool mono = true;
    if (a != nullptr && a->getNumChannels() > 1)
        for (int k = 0; k < a->getNumSamples() && mono; ++k) mono = std::abs (a->getSample (0, k) - a->getSample (1, k)) <= 1.0e-6f;
    {
        const SpinLock::ScopedLockType sl (swapLock);
        slots[(size_t) i].audio = a;
        monoSlot[(size_t) i] = mono;
    }
    recomputeLength();
}

void StemPlayer::recomputeLength()
{
    int64 l = 0;
    const SpinLock::ScopedLockType sl (swapLock);
    for (int i = 0; i < count.load(); ++i)
        if (auto& a = slots[(size_t) i].audio) l = std::max<int64> (l, a->getNumSamples());
    len = l;
}

void StemPlayer::syncMix (const Session& s)
{
    for (int i = 0; i < jmin (maxStems, (int) s.stems.size()); ++i)
    {
        const auto& st = s.stems[(size_t) i];
        slots[(size_t) i].gain = Decibels::decibelsToGain (st.volumeDb, -96.0f);
        slots[(size_t) i].pan = st.pan;
        slots[(size_t) i].mute = st.mute;
        slots[(size_t) i].solo = st.solo;
    }
    master = Decibels::decibelsToGain (s.masterDb, -96.0f);
}

void StemPlayer::addThroughConsole (rtc::Console& con, AudioBuffer<float>& out, int n)
{
    const bool play = playing.load();
    if (play) { silentFor = 0; wasPlaying = true; }
    else
    {
        if (wasPlaying) { silentFor = 0; wasPlaying = false; }
        if (con.poke.exchange (false)) silentFor = 0;
        // parado: la consola sigue sonando unos segundos (colas de reverb / eco y efectos dub)
        if (silentFor > (int64) (6.0 * rate.load())) { for (auto& m : meters) m = m.load() * 0.8f; return; }
    }
    int64 p = pos.load();
    const int64 L = len.load();
    const int cnt = count.load();
    if (refOn.load() && refBuf != nullptr && play)
    {
        // escucha de la referencia (A/B)
        const int64 RL = refBuf->getNumSamples();
        for (int k = 0; k < n && RL > 0; ++k)
        {
            const int64 q = (p + k) % RL;
            out.addSample (0, k, refBuf->getSample (0, (int) q) * refGain);
            if (out.getNumChannels() > 1) out.addSample (1, k, refBuf->getSample (jmin (1, refBuf->getNumChannels() - 1), (int) q) * refGain);
        }
        p += n;
        if (p >= L) { if (loop.load() && L > 0) p %= L; else playing = false; }
        pos = p;
        return;
    }
    float* o0 = out.getWritePointer (0);
    float* o1 = out.getNumChannels() > 1 ? out.getWritePointer (1) : nullptr;
    const float* inL[maxStems] {}; const float* inR[maxStems] {}; bool mono[maxStems] {};
    float outPk = 0;
    for (int done = 0; done < n;)
    {
        const int m = jmin (2048, n - done);
        if (play && p >= L)
        {
            if (loop.load() && L > 0) p = 0;
            else { playing = false; break; }
        }
        for (int i = 0; i < cnt; ++i)
        {
            inL[i] = inR[i] = nullptr; mono[i] = monoSlot[(size_t) i];
            const auto* a = slots[(size_t) i].audio.get();
            if (! play || a == nullptr || ((hold.load() >> i) & 1) != 0) continue;
            const int avail = (int) jlimit<int64> (0, m, (int64) a->getNumSamples() - p);
            float m0 = 0;
            if (avail == m)
            {
                inL[i] = a->getReadPointer (0, (int) p); inR[i] = a->getReadPointer (jmin (1, a->getNumChannels() - 1), (int) p);
            }
            else if (avail > 0)
            {
                float* l = scratch.getWritePointer (2 * i); float* r = scratch.getWritePointer (2 * i + 1);
                FloatVectorOperations::copy (l, a->getReadPointer (0, (int) p), avail);
                FloatVectorOperations::copy (r, a->getReadPointer (jmin (1, a->getNumChannels() - 1), (int) p), avail);
                FloatVectorOperations::clear (l + avail, m - avail); FloatVectorOperations::clear (r + avail, m - avail);
                inL[i] = l; inR[i] = r;
            }
            if (runInsert (i, inL[i], inR[i], m)) mono[i] = false;   // efectos VST / nativos del stem
            if (inL[i] != nullptr) m0 = FloatVectorOperations::findMaximum (inL[i], m);
            meters[(size_t) i] = jmax (m0, meters[(size_t) i].load() * 0.85f);
        }
        if (auto* tm = con.tape.load()) tm->setBlockPosition (p, play);
        con.process (inL, inR, mono, m, conOut.getWritePointer (0), conOut.getWritePointer (1));
        FloatVectorOperations::add (o0 + done, conOut.getReadPointer (0), m);
        if (o1 != nullptr) FloatVectorOperations::add (o1 + done, conOut.getReadPointer (1), m);
        for (int k = 0; k < m; ++k) outPk = jmax (outPk, std::abs (conOut.getSample (0, k)), std::abs (conOut.getSample (1, k)));
        if (play) p += m;
        done += m;
    }
    masterPeak[0] = jmax (outPk, masterPeak[0].load() * 0.85f);
    masterPeak[1] = masterPeak[0].load();
    if (! play) silentFor = outPk < 1.0e-6f ? silentFor + n : 0;
    if (play) pos = p;
}

void StemPlayer::addTo (AudioBuffer<float>& out, int n, double)
{
    if (auto* con = console.load())
    {
        const SpinLock::ScopedTryLockType sl (swapLock);
        // la consola puede conectarse antes de que se instalen los stems: sin buferes preparados todavia
        // (conOut vacio) no se procesa; antes escribia en un puntero nulo y XStudio se cerraba al abrir XTRAKER
        if (sl.isLocked() && conOut.getNumSamples() >= 2048 && scratch.getNumChannels() >= 2 * maxStems)
            addThroughConsole (*con, out, n);
        return;
    }
    if (! playing.load()) { for (auto& m : meters) m = m.load() * 0.8f; masterPeak[0] = masterPeak[0].load() * 0.8f; masterPeak[1] = masterPeak[1].load() * 0.8f; return; }
    const SpinLock::ScopedTryLockType sl (swapLock);
    if (! sl.isLocked()) return;
    int64 p = pos.load();
    const int64 L = len.load();
    if (p >= L)
    {
        if (loop.load() && L > 0) p = 0;
        else { playing = false; return; }
    }
    const int cnt = stemCount.load();
    bool anySolo = false;
    for (int i = 0; i < cnt; ++i) anySolo = anySolo || slots[(size_t) i].solo.load();
    const float mg = master.load();
    const int todo = (int) std::min<int64> (n, L - p);
    float pk[2] {};
    float* o0 = out.getWritePointer (0);
    float* o1 = out.getNumChannels() > 1 ? out.getWritePointer (1) : nullptr;
    for (int i = 0; i < cnt; ++i)
    {
        auto& s = slots[(size_t) i];
        const auto* a = s.audio.get();
        if (a == nullptr) { meters[(size_t) i] = 0.0f; continue; }
        const bool audible = ! s.mute.load() && (! anySolo || s.solo.load());
        const int avail = (int) jlimit<juce::int64> (0, todo, (int64) a->getNumSamples() - p);
        float m = 0.0f;
        if (avail > 0)
        {
            // paneo de potencia constante (como pan_gain de Xtraker)
            const float theta = (jlimit (-1.0f, 1.0f, s.pan.load()) + 1.0f) * MathConstants<float>::pi * 0.25f;
            const float g = s.gain.load() * mg;
            const float gl = std::cos (theta) * MathConstants<float>::sqrt2 * g, gr = std::sin (theta) * MathConstants<float>::sqrt2 * g;
            const float* l = a->getReadPointer (0, (int) p);
            const float* r = a->getReadPointer (1, (int) p);
            runInsert (i, l, r, avail);   // efectos VST / nativos del stem
            for (int k = 0; k < avail; ++k)
            {
                const float vl = l[k] * gl, vr = r[k] * gr;
                m = jmax (m, std::abs (vl), std::abs (vr));
                if (audible)
                {
                    o0[k] += vl;
                    if (o1 != nullptr) o1[k] += vr;
                }
            }
        }
        meters[(size_t) i] = audible ? jmax (m, meters[(size_t) i].load() * 0.85f) : 0.0f;
    }
    for (int k = 0; k < todo; ++k) { pk[0] = jmax (pk[0], std::abs (o0[k])); if (o1 != nullptr) pk[1] = jmax (pk[1], std::abs (o1[k])); }
    masterPeak[0] = jmax (pk[0], masterPeak[0].load() * 0.85f);
    masterPeak[1] = jmax (pk[1], masterPeak[1].load() * 0.85f);
    pos = p + todo;
}
}
