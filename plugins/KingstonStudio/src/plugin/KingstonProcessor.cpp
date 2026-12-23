#include "plugin/KingstonProcessor.h"
#include "plugin/KingstonEditor.h"
#include "KingstonData.h"

#include <cmath>
#include <set>

using namespace kingston;

namespace
{
    constexpr double kMaxSample = 60.0;      // segundos por muestra
    juce::String slug (const juce::String& s) { return juce::File::createLegalFileName (s).trim(); }
    std::vector<uint8_t> bytes (const juce::File& f, juce::int64 limit)
    {
        juce::MemoryBlock mb; if (f.getSize() > limit || ! f.loadFileAsData (mb)) return {};
        auto* d = static_cast<const uint8_t*> (mb.getData()); return { d, d + mb.getSize() };
    }
}

//============================================================================== busqueda de ROM y bancos en segundo plano
struct KingstonProcessor::Scanner final : public juce::Thread
{
    KingstonProcessor& p; juce::File root;
    std::shared_ptr<SampleBank> bank = std::make_shared<SampleBank>();
    std::vector<std::pair<juce::String, std::vector<FmVoice>>> fm;
    juce::String text; std::atomic<bool> done { false };
    Scanner (KingstonProcessor& o, juce::File r) : juce::Thread ("Kingston ROMs"), p (o), root (std::move (r)) {}
    ~Scanner() override { stopThread (20000); }

    void folder (const juce::File& dir, const std::string& machine)
    {
        for (const auto& e : juce::RangedDirectoryIterator (dir, true, "*", juce::File::findFiles))
        {
            if (threadShouldExit()) return;
            const auto f = e.getFile(); std::string note;
            if (f.hasFileExtension ("syx")) { syx (f); continue; }
            if (f.hasFileExtension ("txt;zip;pdf;jpg;png;mid;exe;dll;json")) continue;
            if (isAudio (f) && ! f.hasFileExtension ("wav"))
            {
                Sample s; Zone z; double r = 44100; if (! p.readAudio (f, z.data, r, kMaxSample)) continue;
                z.rate = (float) r; s.user = true; s.zones.push_back (std::move (z)); bank->add (machine + "/" + f.getFileNameWithoutExtension().toStdString(), std::move (s)); continue;
            }
            auto d = bytes (f, 64 << 20);
            if (! d.empty()) addRomFile (*bank, machine, f.getFileName().toStdString(), d, note);
        }
    }
    void d50 (const juce::File& dir)
    {
        if (haveD50 || ! dir.isDirectory()) return;
        std::vector<std::vector<uint8_t>> all;
        for (const auto& e : juce::RangedDirectoryIterator (dir, true, "*", juce::File::findFiles))
            if (e.getFileSize() == 65536 || e.getFileSize() == 262144 || e.getFileSize() == 524288) all.push_back (bytes (e.getFile(), 1 << 20));
        if (all.size() >= 2 && addD50 (*bank, all)) haveD50 = true;
    }
    void syx (const juce::File& f)
    {
        auto v = parseFmSysex (bytes (f, 1 << 20));
        if (! v.empty() && fm.size() < 60) fm.emplace_back (f.getFileNameWithoutExtension(), std::move (v));
    }
    void run() override
    {
        for (auto& m : machines())
        {
            const auto dir = root.getChildFile (juce::String (m));
            if (m == "D50") d50 (dir);
            if (m != "D50" || ! haveD50) folder (dir, m);
        }
        for (const auto& e : juce::RangedDirectoryIterator (root.getChildFile ("FM"), true, "*.syx", juce::File::findFiles)) syx (e.getFile());
        // lo que ya encontraron las otras maquinas de XStudio
        const auto app = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
        d50 (app.getChildFile ("XS-50").getChildFile ("roms"));
        if (const auto dmx = app.getChildFile ("XS-81").getChildFile ("roms"); dmx.isDirectory()) folder (dmx, "DMX");
        // carpetas del escritorio con nombre de sintetizador
        const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
        for (const auto& desk : { juce::File::getSpecialLocation (juce::File::userDesktopDirectory), home.getChildFile ("OneDrive").getChildFile ("Desktop") })
            for (const auto& e : juce::RangedDirectoryIterator (desk, false, "*", juce::File::findDirectories))
            {
                if (threadShouldExit()) return;
                const auto n = e.getFile().getFileName().toLowerCase();
                if (n.contains ("d50") || n.contains ("d-50") || n.contains ("d 50") || n.contains ("roland")) d50 (e.getFile());
                if (n.contains ("dx100") || n.contains ("dx7") || n.contains ("tx81") || n.contains ("yamaha"))
                    for (const auto& s : juce::RangedDirectoryIterator (e.getFile(), true, "*.syx", juce::File::findFiles)) syx (s.getFile());
            }
        const int n = bank->userCount(); int voices = 0; for (auto& b : fm) voices += (int) b.second.size();
        text = n == 0 && voices == 0 ? juce::String ("Sonidos propios (la carpeta ROMs esta vacia)") : juce::String (n) + " sonidos de ROM, " + juce::String (voices) + " voces FM";
        done = true;
    }
    bool haveD50 = false;
};

//============================================================================== exportacion de pistas
struct KingstonProcessor::Exporter final : public juce::Thread
{
    std::shared_ptr<const Compiled> c; StemJob job; int pattern = 0; double bpm = 96;
    std::atomic<float> progress { 0 }; std::atomic<bool> done { false }; juce::String result;
    Exporter() : juce::Thread ("Kingston stems") {}
    ~Exporter() override { stopThread (20000); }
    void run() override
    {
        const auto& P = c->p;
        double ticks = 0;
        if (job.song && ! P.song.empty()) for (auto& s : P.song) ticks += (double) P.pats[(size_t) juce::jlimit (0, (int) P.pats.size() - 1, s.pattern)].length() * juce::jmax (1, s.repeats);
        else ticks = P.pats[(size_t) pattern].length();
        const auto main = (juce::int64) std::ceil (ticks / kPpq * 60.0 / bpm * job.rate), total = main + (juce::int64) (8 * job.rate);
        job.folder.createDirectory();
        std::vector<std::unique_ptr<juce::AudioFormatWriter>> w (18);
        juce::WavAudioFormat wav;
        auto open = [&] (size_t i, const juce::String& name)
        {
            const auto f = job.folder.getChildFile (slug (name) + ".wav"); f.deleteFile();
            if (auto out = f.createOutputStream()) { w[i].reset (wav.createWriterFor (out.get(), job.rate, 2, job.bits, {}, 0)); if (w[i] != nullptr) out.release(); }
            return w[i] != nullptr;
        };
        bool ok = open (17, "00 Mezcla") && open (16, "17 Efectos (delay y reverb)");
        int stems = 0;
        for (size_t i = 0; i < kChannels && ok; ++i)
        {
            bool used = false; for (auto& q : P.pats) used = used || ! q.notes[i].empty();
            if (used && ! P.ch[i].mute) { ok = open (i, juce::String ((int) i + 1).paddedLeft ('0', 2) + " " + juce::String (P.ch[i].name)); ++stems; }
        }
        if (! ok) { result = "No pude escribir en " + job.folder.getFullPathName(); done = true; return; }
        Workstation e; e.prepare (job.rate); e.setProject (c.get()); e.setLoop (false);
        if (job.song && ! P.song.empty()) e.setSongMode (true); else e.setPattern (pattern);
        e.play();
        constexpr int B = 1024; juce::AudioBuffer<float> b (36, B);
        juce::int64 pos = 0;
        while (pos < total && ! threadShouldExit())
        {
            StemOut so; for (int i = 0; i < kChannels; ++i) for (int s = 0; s < 2; ++s) so.ch[i][s] = b.getWritePointer (i * 2 + s);
            so.fx[0] = b.getWritePointer (32); so.fx[1] = b.getWritePointer (33);
            e.render (b.getWritePointer (34), b.getWritePointer (35), B, &so);
            for (int i = 0; i < 18; ++i) if (auto* x = w[(size_t) i].get()) { const float* ch[2] = { b.getReadPointer (i * 2), b.getReadPointer (i * 2 + 1) }; x->writeFromFloatArrays (ch, 2, B); }
            pos += B; progress = (float) juce::jmin (0.99, (double) pos / (double) main);
            if (pos > main && e.silent()) break;
        }
        w.clear();
        result = threadShouldExit() ? juce::String ("Exportacion cancelada") : juce::String (stems) + " pistas + efectos + mezcla en " + job.folder.getFullPathName();
        done = true;
    }
};

//==============================================================================
juce::AudioProcessor::BusesProperties KingstonProcessor::makeBuses()
{
    BusesProperties b;
   #if ! defined (KINGSTON_EMBEDDED)
    b = b.withInput ("Sampler", juce::AudioChannelSet::stereo(), juce::JUCEApplicationBase::isStandaloneApp());
   #endif
    b = b.withOutput ("Mezcla", juce::AudioChannelSet::stereo(), true);
   #if ! defined (KINGSTON_EMBEDDED)
    for (int i = 1; i <= kChannels; ++i) b = b.withOutput ("Canal " + juce::String (i), juce::AudioChannelSet::stereo(), false);
   #endif
    return b;
}

KingstonProcessor::KingstonProcessor() : AudioProcessor (makeBuses())
{
    formats.registerBasicFormats();
    for (auto& c : ccIn) c = -1;
    keyChannel.fill (-1);
    addParameter (pSiren = new juce::AudioParameterBool (juce::ParameterID ("siren", 1), "Dub Siren", false));
    addParameter (pThrow = new juce::AudioParameterBool (juce::ParameterID ("throw", 1), "Delay Throw", false));
    engine.setListener (heard, this);
    resetCcMap();
    // riddims y presets de fabrica
    for (int i = 0; i < KingstonData::namedResourceListSize; ++i)
    {
        const juce::String file (KingstonData::originalFilenames[i]);
        if (! file.endsWith (".json")) continue;
        int size = 0; const auto* d = KingstonData::getNamedResource (KingstonData::namedResourceList[i], size);
        const auto text = juce::String::fromUTF8 (d, size);
        Json j; std::string err;
        if (! Json::parse (text.toStdString(), j, err)) { jassertfalse; continue; }
        if (file == "presets.json")
        {
            for (auto& e : j.a) if (auto* q = e.get ("patch")) presets.push_back ({ juce::String (e.str ("cat")), patchFromJson (*q) });
            for (auto& v : fmFactory())      // y todos los programas FM
            {
                Patch q; q.name = v.name; q.engine = Engine::FM; q.fm = v; q.engineDefaults(); q.k[kRelease] = 0.25f; q.volume = 0.6f;
                presets.push_back ({ "Programas FM", q });
            }
        }
        else riddims.push_back ({ file + "|" + juce::String (j.str ("name")), juce::String (j.str ("style")), text, j.num ("bpm", 0) });
    }
    std::sort (riddims.begin(), riddims.end(), [] (const Riddim& a, const Riddim& b) { return a.name < b.name; });
    for (auto& r : riddims) r.name = r.name.fromFirstOccurrenceOf ("|", false, false);
    bank = std::make_shared<SampleBank>();
    loadSettings();
    if (! riddims.empty()) loadRiddim (0); else publish();
    undoList.clear();
    rescan();
    startTimerHz (60);
}

KingstonProcessor::~KingstonProcessor()
{
    stopTimer();
    exporter.reset(); scanner.reset();
    saveSettings();
}

//============================================================================== ajustes
void KingstonProcessor::loadSettings()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Kingston"; o.filenameSuffix = ".settings"; o.folderName = "XStudio"; o.osxLibrarySubFolder = "Application Support";
    settings = std::make_unique<juce::PropertiesFile> (o);
    stepIndex = juce::jlimit (0, 6, settings->getIntValue ("timing", 3));
    countInEnabled = settings->getBoolValue ("countIn", true); multiChannelMidi = settings->getBoolValue ("multi", false);
    aMulti = multiChannelMidi;
    for (auto& s : juce::StringArray::fromTokens (settings->getValue ("cc"), ";", {}))
        if (s.contains ("=")) ccMap[juce::jlimit (0, 127, s.getIntValue())] = s.fromFirstOccurrenceOf ("=", false, false);
}
void KingstonProcessor::saveSettings()
{
    settings->setValue ("timing", stepIndex); settings->setValue ("countIn", countInEnabled); settings->setValue ("multi", multiChannelMidi);
    juce::String cc; for (auto& [n, id] : ccMap) cc << n << "=" << id << ";";
    settings->setValue ("cc", cc); settings->saveIfNeeded();
}
void KingstonProcessor::resetCcMap()
{
    ccMap = { { 70, "k0" }, { 71, "k1" }, { 72, "k2" }, { 73, "k8" }, { 74, "volume" }, { 75, "delaySend" }, { 76, "reverbSend" }, { 77, "fx.master" }, { 7, "volume" }, { 10, "pan" } };
}
juce::File KingstonProcessor::romFolder() const
{
    const auto env = juce::SystemStats::getEnvironmentVariable ("KINGSTON_ROMS", {});
    if (env.isNotEmpty()) return juce::File (env);
    const juce::String s = settings->getValue ("roms");
    return s.isNotEmpty() && juce::File (s).isDirectory() ? juce::File (s) : xstudio::bridgeFolder ("Kingston").getChildFile ("ROMs");
}
void KingstonProcessor::setRomFolder (const juce::File& f) { settings->setValue ("roms", f.getFullPathName()); saveSettings(); rescan(); }
juce::File KingstonProcessor::libraryFolder() const
{
    const juce::File s (settings->getValue ("library", "/")); if (settings->getValue ("library").isNotEmpty() && s.isDirectory()) return s;
    const auto desk = juce::File::getSpecialLocation (juce::File::userDesktopDirectory);
    if (const auto e = desk.getChildFile ("mpc expansions"); e.isDirectory()) return e;
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory);
}
void KingstonProcessor::setLibraryFolder (const juce::File& f) { settings->setValue ("library", f.getFullPathName()); saveSettings(); }

void KingstonProcessor::rescan()
{
    const auto root = romFolder();
    if (! root.isDirectory() || root == xstudio::bridgeFolder ("Kingston").getChildFile ("ROMs"))
    {
        for (auto& m : machines()) root.getChildFile (juce::String (m)).createDirectory();
        root.getChildFile ("FM").createDirectory();
        if (const auto t = root.getChildFile ("LEEME.txt"); ! t.existsAsFile())
            t.replaceWithText ("Pon aqui tus ROM (.bin) o tus muestras (.wav, .aif, .mp3, .snd), cada una en la carpeta de su maquina,\r\ny los bancos .syx de DX7 / DX100 / TX81Z en FM. Luego pulsa ROMs > Volver a leer en la barra de la Kingston.\r\n"
                               "Un archivo que se llame como un sonido de fabrica (por ejemplo DMX\\Kick.wav) lo sustituye en todos los riddims.\r\n");
    }
    scanner = std::make_unique<Scanner> (*this, root);
    romText = "Leyendo la carpeta ROMs...";
    scanner->startThread();
}
void KingstonProcessor::setBank (std::shared_ptr<SampleBank> b)
{
    for (auto& [n, s] : userSamples) b->add (n, s);
    bank = std::move (b);
    publish();
}
std::vector<std::string> KingstonProcessor::soundNames() const
{
    std::set<std::string> seen; std::vector<std::string> out;
    for (auto* b : { static_cast<const SampleBank*> (bank.get()), &modeledBank() }) for (auto& n : b->names()) if (seen.insert (SampleBank::key (n)).second) out.push_back (n);
    std::sort (out.begin(), out.end());
    return out;
}

//============================================================================== edicion
void KingstonProcessor::publish()
{
    ++rev;
    auto c = compile (proj, bank);
    alive.push_back (c);
    live = c.get();
    // se sueltan los que el hilo de audio ya no puede estar mirando
    for (size_t i = 0; i + 1 < alive.size();)
        if (auto* q = alive[i].get(); q != taking.load() && q != using_.load() && q != live.load()) alive.erase (alive.begin() + (long) i); else ++i;
}
void KingstonProcessor::pushUndo (const juce::String& id)
{
    const auto now = juce::Time::getMillisecondCounter();
    if (id.isNotEmpty() && id == lastEditId && now - lastEditTime < 1500) { lastEditTime = now; return; }
    lastEditId = id; lastEditTime = now;
    undoList.push_back ({ proj, id }); if (undoList.size() > 60) undoList.erase (undoList.begin());
    redoList.clear();
}
void KingstonProcessor::edit (const std::function<void (Project&)>& f, const juce::String& id) { pushUndo (id); f (proj); if (proj.pats.empty()) proj.pats.emplace_back(); publish(); }
void KingstonProcessor::undo() { if (undoList.empty()) return; redoList.push_back ({ proj, {} }); proj = undoList.back().p; undoList.pop_back(); lastEditId = {}; publish(); }
void KingstonProcessor::redo() { if (redoList.empty()) return; undoList.push_back ({ proj, {} }); proj = redoList.back().p; redoList.pop_back(); lastEditId = {}; publish(); }

float* KingstonProcessor::param (Project& p, int selected, const juce::String& id)
{
    if (id.startsWith ("fx."))
    {
        auto& f = p.fx; const auto n = id.substring (3);
        const std::pair<const char*, float*> t[] = { { "delayFeedback", &f.delayFeedback }, { "delayTone", &f.delayTone }, { "delayMix", &f.delayMix }, { "springDecay", &f.springDecay }, { "springTone", &f.springTone }, { "springMix", &f.springMix },
            { "consoleHp", &f.consoleHp }, { "drive", &f.drive }, { "limiter", &f.limiter }, { "master", &f.master }, { "sirenPitch", &f.sirenPitch }, { "sirenRate", &f.sirenRate }, { "sirenDepth", &f.sirenDepth }, { "sirenLevel", &f.sirenLevel } };
        for (auto& [a, b] : t) if (n == a) return b;
        return nullptr;
    }
    const int ch = id.containsChar (':') ? juce::jlimit (1, kChannels, id.fromFirstOccurrenceOf (":", false, false).getIntValue()) - 1 : selected;
    const auto n = id.upToFirstOccurrenceOf (":", false, false); auto& c = p.ch[(size_t) ch];
    if (n.length() >= 2 && n[0] == 'k' && juce::CharacterFunctions::isDigit (n[1])) return &c.k[(size_t) juce::jlimit (0, kNumKnobs - 1, n.substring (1).getIntValue())];
    const std::pair<const char*, float*> t[] = { { "volume", &c.volume }, { "pan", &c.pan }, { "delaySend", &c.delaySend }, { "reverbSend", &c.reverbSend }, { "clock", &c.clock }, { "insRate", &c.insRate }, { "insDepth", &c.insDepth },
        { "insMix", &c.insMix }, { "eqLow", &c.eqLow }, { "eqMid", &c.eqMid }, { "eqHigh", &c.eqHigh } };
    for (auto& [a, b] : t) if (n == a) return b;
    return nullptr;
}
float KingstonProcessor::get (const juce::String& id) const { auto* f = param (const_cast<Project&> (proj), selected(), id); return f ? *f : 0.0f; }
void KingstonProcessor::set (const juce::String& id, float v)
{
    v = juce::jlimit (0.0f, 1.0f, v);
    if (get (id) == v) return;
    edit ([&] (Project& p) { if (auto* f = param (p, selected(), id)) *f = v; }, id + "@" + juce::String (selected()));
}
void KingstonProcessor::select (int c) { sel = juce::jlimit (0, kChannels - 1, c); ++rev; }

//============================================================================== proyectos
void KingstonProcessor::loadRiddim (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) riddims.size())) return;
    juce::String err;
    if (readJson (riddims[(size_t) i].json, err)) currentRiddim = i;
}
void KingstonProcessor::newProject()
{
    pushUndo ({});
    auto keep = proj; proj.name = "Riddim nuevo"; proj.style = {}; proj.pats.assign (1, Pattern {}); proj.song.clear();
    send ({ Cmd::Pattern, 0 }); setSongMode (false); publish();
}
bool KingstonProcessor::readJson (const juce::String& text, juce::String& error)
{
    Json j; std::string err; Project p;
    if (! Json::parse (text.toStdString(), j, err) || ! projectFromJson (j, p, err)) { error = "No es un proyecto valido: " + juce::String (err); return false; }
    std::map<std::string, Sample> samples;
    if (auto* s = j.get ("samples"))
        for (auto& [name, v] : s->o)
        {
            Sample q; q.user = true;
            if (auto* zs = v.get ("zones")) for (auto& z : zs->a)
            {
                juce::MemoryOutputStream raw; if (! juce::Base64::convertFromBase64 (raw, juce::String (z.str ("data")))) continue;
                Zone o; o.rate = (float) juce::jlimit (1000.0, 384000.0, z.num ("rate", 44100)); o.root = (float) z.num ("root", 60); o.loop = z.num ("loop", 0) != 0;
                const auto* d = static_cast<const uint8_t*> (raw.getData()); o.data.resize (raw.getDataSize() / 2);
                for (size_t i = 0; i < o.data.size(); ++i) o.data[i] = (float) (int16_t) (d[i * 2] | d[i * 2 + 1] << 8) / 32768.0f;
                o.loopStart = juce::jlimit (0, juce::jmax (0, (int) o.data.size() - 1), (int) z.num ("loopStart", 0));
                if (! o.data.empty()) q.zones.push_back (std::move (o));
            }
            if (! q.zones.empty()) samples[name] = std::move (q);
        }
    pushUndo ({});
    proj = std::move (p);
    if (! samples.empty()) { auto b = std::make_shared<SampleBank> (*bank); for (auto& [n, s] : samples) { userSamples[n] = s; b->add (n, s); } bank = b; }
    pending.clear(); openNotes.clear(); uiPattern = 0;
    send ({ Cmd::Pattern, 0 });
    if (songOn) send ({ Cmd::Song, 1 });
    publish();
    return true;
}
juce::String KingstonProcessor::writeJson() const
{
    auto j = projectToJson (proj);
    auto all = Json::object();
    for (auto& [name, s] : userSamples)
    {
        bool used = false; for (auto& c : proj.ch) used = used || c.source == name || c.source2 == name || c.rom == name;
        if (! used) continue;
        auto zones = Json::array();
        for (auto& z : s.zones)
        {
            std::vector<uint8_t> d (z.data.size() * 2);
            for (size_t i = 0; i < z.data.size(); ++i) { const int v = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, z.data[i]) * 32767.0f); d[i * 2] = (uint8_t) (v & 255); d[i * 2 + 1] = (uint8_t) (v >> 8 & 255); }
            auto o = Json::object(); o.set ("rate", (double) z.rate); o.set ("root", (double) z.root); if (z.loop) { o.set ("loop", true); o.set ("loopStart", z.loopStart); }
            o.set ("data", juce::Base64::toBase64 (d.data(), d.size()).toStdString()); zones.a.push_back (std::move (o));
        }
        auto o = Json::object(); o.set ("zones", zones); all.set (name, o);
    }
    if (! all.o.empty()) j.set ("samples", all);
    return juce::String (j.dump());
}
void KingstonProcessor::getStateInformation (juce::MemoryBlock& mb) { const auto t = writeJson(); mb.append (t.toRawUTF8(), t.getNumBytesAsUTF8()); }
void KingstonProcessor::setStateInformation (const void* d, int n)
{
    juce::String err; const auto text = juce::String::fromUTF8 (static_cast<const char*> (d), n);
    if (! readJson (text, err)) { say (err); return; }
    currentRiddim = -1; for (size_t i = 0; i < riddims.size(); ++i) if (riddims[i].name == juce::String (proj.name)) currentRiddim = (int) i;
}
void KingstonProcessor::loadPreset (const Patch& q, int c)
{
    edit ([&] (Project& p)
    {
        auto& d = p.ch[(size_t) c]; const auto old = d; d = q;
        d.volume = q.volume; d.pan = old.pan; d.mute = old.mute; d.solo = old.solo; d.padNote = old.padNote; d.shift = old.shift;
        d.delaySend = juce::jmax (q.delaySend, old.delaySend); d.reverbSend = old.reverbSend; if (d.choke == 0) d.choke = old.oneShot && q.oneShot ? old.choke : 0;
    });
}

//============================================================================== transporte y secuencias
void KingstonProcessor::send (Cmd c)
{
    const auto s = cmdFifo.write (1);
    if (s.blockSize1 > 0) cmds[(size_t) s.startIndex1] = c;
}
void KingstonProcessor::play() { if (playing()) { send ({ Cmd::Play, 0 }); return; } send ({ Cmd::Play, recOn && countInEnabled ? kTicksBar : 0 }); }
void KingstonProcessor::stop() { send ({ Cmd::Stop }); recOn = false; }
void KingstonProcessor::toggleRecord() { recOn = ! recOn; if (recOn) lastEditId = {}; }
void KingstonProcessor::choosePattern (int i)
{
    i = juce::jlimit (0, (int) proj.pats.size() - 1, i);
    if (songOn) setSongMode (false);
    if (playing()) send ({ Cmd::Queue, i }); else { send ({ Cmd::Pattern, i }); uiPattern = i; }
    ++rev;
}
void KingstonProcessor::setSongMode (bool on) { songOn = on && ! proj.song.empty(); send ({ Cmd::Song, songOn ? 1 : 0 }); ++rev; }
void KingstonProcessor::setTimingStep (int i) { stepIndex = juce::jlimit (0, 6, i); if (repeatOn) setNoteRepeat (true); ++rev; }
void KingstonProcessor::setNoteRepeat (bool on)
{
    repeatOn = on;
    aRepeat = on ? kTimingSteps[stepIndex == 0 ? 3 : stepIndex] : 0;      // con la correccion en OFF repite a 1/16
    ++rev;
}
void KingstonProcessor::setErase (bool on) { eraseOn = on; aErase = on; if (! on) for (auto& e : eraseHeld) e = false; ++rev; }
void KingstonProcessor::tapTempo()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (! taps.empty() && now - taps.back() > 2000) taps.clear();
    taps.push_back (now); if (taps.size() > 6) taps.erase (taps.begin());
    if (taps.size() < 2) return;
    const double bpm = 60000.0 * (double) (taps.size() - 1) / (taps.back() - taps.front());
    edit ([&] (Project& p) { p.bpm = juce::jlimit (40.0, 250.0, std::round (bpm * 10) / 10); }, "bpm");
}
void KingstonProcessor::quantiseChannel()
{
    const int step = kTimingSteps[stepIndex], pt = editPattern(), c = selected();
    edit ([&] (Project& p) { auto& q = p.pats[(size_t) pt]; for (auto& n : q.notes[(size_t) c]) n.tick = timingCorrect (n.tick, step, q.length()); });
}
void KingstonProcessor::clearChannel() { const int pt = editPattern(), c = selected(); edit ([&] (Project& p) { p.pats[(size_t) pt].notes[(size_t) c].clear(); }); }
void KingstonProcessor::clearPattern() { const int pt = editPattern(); edit ([&] (Project& p) { for (auto& n : p.pats[(size_t) pt].notes) n.clear(); }); }
int KingstonProcessor::insertNote (int c, Note n)
{
    const int pt = editPattern(); int at = 0;
    edit ([&] (Project& p)
    {
        auto& v = p.pats[(size_t) pt].notes[(size_t) c];
        for (size_t i = 0; i < v.size(); ++i) if (v[i].tick == n.tick && v[i].note == n.note) { v[i] = n; at = (int) i; return; }
        v.push_back (n); at = (int) v.size() - 1;
    });
    return at;
}
void KingstonProcessor::setPowered (bool on) { poweredOn = on; if (! on) { recorder.stopWav(); recOn = false; keyboard.allNotesOff (0); } ++rev; }

//============================================================================== tocar desde la pantalla
void KingstonProcessor::padDown (int pad, float v)
{
    if (levels == Levels::Off && ! eraseOn) select (pad);
    send ({ Cmd::PadOn, pad, juce::jlimit (1, 127, (int) std::lround (v * 127)) });
}
void KingstonProcessor::padUp (int pad) { send ({ Cmd::PadOff, pad }); }
void KingstonProcessor::keyDown (int note, float v) { keyboard.noteOn (1, note, v); }
void KingstonProcessor::keyUp (int note) { keyboard.noteOff (1, note, 0); }

//============================================================================== hilo de mensajes: grabacion, borrado y mandos MIDI
// el tick que suena lleva el swing puesto: se busca el paso de la rejilla que cae mas cerca
int KingstonProcessor::straightTick (double played, int step, int length) const
{
    const int base = (int) played / step; int best = 0; double err = 1e9;
    for (int k = juce::jmax (0, base - 48 / step - 2); k <= base + 48 / step + 2; ++k) { const double e = std::abs (swungTick (k * step, proj) - played); if (e < err - 1e-9) { err = e; best = k * step; } }
    juce::ignoreUnused (length);
    return best;
}
void KingstonProcessor::drainRecording()
{
    const double now = uiTick.load(); const int pt = editPattern(), len = proj.pats[(size_t) pt].length(), step = kTimingSteps[stepIndex];
    if (now < lastTick - 1) ++laps;
    auto close = [&] (const Rec& on, double length)
    {
        int t = straightTick (on.tick, step, len), lap = laps - (on.tick > now + 1 ? 1 : 0);
        if (t >= len) { t -= len; ++lap; }
        pending.push_back ({ on.channel, { t % len, juce::jlimit (6, len, (int) std::lround (length)), on.note, on.vel }, pt, (double) swungTick (t, proj) + 3, lap });
    };
    const auto s = recFifo.read (recFifo.getNumReady());
    auto take = [&] (const Rec& r)
    {
        if (r.length > 0) { close (r, r.length); return; }
        if (r.vel > 0) { openNotes.push_back (r); return; }
        for (size_t i = 0; i < openNotes.size(); ++i)
            if (openNotes[i].channel == r.channel && openNotes[i].note == r.note)
            { double l = r.tick - openNotes[i].tick; if (l < 0) l += len; close (openNotes[i], l); openNotes.erase (openNotes.begin() + (long) i); return; }
    };
    for (int i = 0; i < s.blockSize1; ++i) take (recs[(size_t) (s.startIndex1 + i)]);
    for (int i = 0; i < s.blockSize2; ++i) take (recs[(size_t) (s.startIndex2 + i)]);
    // cada nota entra cuando la secuencia ya paso por su sitio: asi no suena dos veces
    std::vector<Pending> ready;
    for (size_t i = 0; i < pending.size();)
    {
        const auto& p = pending[i];
        if (! playing() || laps > p.laps || (laps == p.laps && now > p.after)) { ready.push_back (p); pending.erase (pending.begin() + (long) i); } else ++i;
    }
    if (! playing()) openNotes.clear();
    if (! ready.empty())
        edit ([&] (Project& p)
        {
            for (auto& r : ready)
            {
                if (r.pattern >= (int) p.pats.size()) continue;
                auto& v = p.pats[(size_t) r.pattern].notes[(size_t) r.channel]; bool found = false;
                for (auto& n : v) if (n.tick == r.n.tick && n.note == r.n.note) { n = r.n; found = true; }
                if (! found) v.push_back (r.n);
            }
        }, "rec");
}
void KingstonProcessor::drainErase()
{
    uint32_t mask = 0; for (size_t i = 0; i < kChannels; ++i) if (eraseHeld[i]) mask |= 1u << i;
    const uint32_t tapped = eraseTap.exchange (0); if (! playing()) mask = tapped;      // parada basta un toque
    engine.hush = playing() ? mask : 0;
    if (mask == 0) return;
    const int pt = editPattern(); const double now = uiTick.load(), last = lastTick; bool any = false;
    auto gone = [&] (const Note& n) { const double t = swungTick (n.tick, proj); return ! playing() || (now >= last ? t >= last - 1 && t <= now : t >= last - 1 || t <= now); };
    for (size_t i = 0; i < kChannels; ++i) if (mask >> i & 1) for (auto& n : proj.pats[(size_t) pt].notes[i]) any = any || gone (n);
    if (any) edit ([&] (Project& p) { for (size_t i = 0; i < kChannels; ++i) if (mask >> i & 1) { auto& v = p.pats[(size_t) pt].notes[i]; v.erase (std::remove_if (v.begin(), v.end(), gone), v.end()); } }, "erase");
}
void KingstonProcessor::timerCallback()
{
    aLevels = (int) levels; aFull = fullLevel; aMulti = multiChannelMidi; engine.metronome = metroOn || recOn.load();
    if (scanner != nullptr && scanner->done)
    {
        fmBanks = scanner->fm; romText = scanner->text; auto b = scanner->bank; scanner.reset(); setBank (b);
    }
    if (exporter != nullptr && exporter->done) { say (exporter->result); exporter.reset(); }
    if (sampDone.exchange (false))
    {
        take.data.assign (sampBuf.begin(), sampBuf.begin() + sampPos.load()); take.rate = rate; take.start = 0; take.end = 1; take.name = "Muestra " + juce::Time::getCurrentTime().formatted ("%H%M%S"); ++rev;
    }
    drainRecording(); drainErase();
    lastTick = uiTick.load();
    if (const int cc = lastCc.exchange (-1); cc >= 0 && learnId.isNotEmpty())
    {
        for (auto it = ccMap.begin(); it != ccMap.end();) if (it->second == learnId) it = ccMap.erase (it); else ++it;
        ccMap[cc] = learnId; say ("CC " + juce::String (cc) + " mueve ahora ese mando"); learnId = {}; saveSettings();
    }
    for (int i = 0; i < 128; ++i)
        if (const int v = ccIn[(size_t) i].exchange (-1); v >= 0)
            if (auto it = ccMap.find (i); it != ccMap.end()) set (it->second, (float) v / 127.0f);
}

//============================================================================== hilo de audio
void KingstonProcessor::heard (void* u, int c, int note, int vel, double tick, int sample, Workstation::Source from)
{
    auto& p = *static_cast<KingstonProcessor*> (u);
    ++p.hits[(size_t) c];
    p.recorder.note (c < 8 ? 36 + c : note, vel, sample);       // la bateria, en las notas de sus pads
    if (from == Workstation::Source::Sequence || ! p.recOn.load() || ! p.engine.playing()) return;
    if (p.engine.countIn() > 12) return;                       // un golpe justo antes del 1 cuenta como el 1
    const auto s = p.recFifo.write (1);
    if (s.blockSize1 > 0) p.recs[(size_t) s.startIndex1] = { c, note, vel, from == Workstation::Source::Repeat ? (int) (p.engine.repeat() * 0.9) : 0, tick };
}
void KingstonProcessor::liveNote (int c, int note, int vel) { if (engine.repeat() > 0) engine.holdRepeat (c, note, vel); else engine.noteOn (c, note, vel); }
void KingstonProcessor::liveOff (int c, int note)
{
    engine.releaseRepeat (c, note); engine.noteOff (c, note);
    if (! recOn.load() || ! engine.playing()) return;
    const auto s = recFifo.write (1);
    if (s.blockSize1 > 0) recs[(size_t) s.startIndex1] = { c, note, 0, 0, engine.tick() };
}
void KingstonProcessor::padEvent (int pad, int vel)
{
    pad &= 15; const auto* c = using_.load(); if (c == nullptr) return;
    if (vel <= 0) { const auto q = padPlayed[(size_t) pad]; eraseHeld[(size_t) q[0]] = false; liveOff (q[0], q[1]); return; }
    const int lv = aLevels.load(), ch = lv ? sel.load() : pad; int note = c->p.ch[(size_t) ch].padNote;
    if (aErase.load()) { padPlayed[(size_t) pad] = { ch, note }; eraseHeld[(size_t) ch] = true; eraseTap |= 1u << ch; return; }
    if (lv == 1) vel = (pad + 1) * 8 - 1; else if (lv == 2) note = juce::jlimit (0, 127, note + pad);
    if (lv != 1 && aFull.load()) vel = 127;
    padPlayed[(size_t) pad] = { ch, note };
    liveNote (ch, note, vel);
}
void KingstonProcessor::run (const Cmd& c)
{
    switch (c.t)
    {
        case Cmd::NoteOn: liveNote (c.a, c.b, c.c); break;
        case Cmd::NoteOff: liveOff (c.a, c.b); break;
        case Cmd::Play: engine.stop(); engine.play (0, c.a); break;
        case Cmd::Stop: engine.stop(); engine.locate (0); break;
        case Cmd::Pattern: engine.setPattern (c.a); break;
        case Cmd::Queue: engine.queuePattern (c.a); break;
        case Cmd::Song: engine.setSongMode (c.a != 0); break;
        case Cmd::AllOff: engine.allNotesOff(); break;
        case Cmd::PadOn: padEvent (c.a, c.b); break;
        case Cmd::PadOff: padEvent (c.a, 0); break;
        default: break;
    }
}
void KingstonProcessor::handleMidi (const juce::MidiMessage& m, int)
{
    const int mc = m.getChannel(), n = m.getNoteNumber();
    const int ch = aMulti.load() ? juce::jlimit (0, 15, mc - 1) : sel.load();
    if (m.isNoteOn() || m.isNoteOff())
    {
        if (mc == 10 && ! aMulti.load()) { if (n >= 36 && n < 52) padEvent (n - 36, m.isNoteOn() ? m.getVelocity() : 0); return; }
        int& at = keyChannel[(size_t) n];
        if (m.isNoteOn()) { if (at >= 0) liveOff (at, n); at = ch; liveNote (ch, n, m.getVelocity()); }
        else if (at >= 0) { if (sustain) { if (sustained.size() < sustained.capacity()) sustained.push_back ({ at, n }); } else liveOff (at, n); at = -1; }
    }
    else if (m.isPitchWheel()) bend = juce::jlimit (-1.0f, 1.0f, (float) (m.getPitchWheelValue() - 8192) / 8191.0f);
    else if (m.isController())
    {
        const int cc = m.getControllerNumber(), v = m.getControllerValue();
        if (cc == 1) mod = (float) v / 127.0f;
        else if (cc == 64) { sustain = v >= 64; if (! sustain) { for (auto& [c, k] : sustained) if (keyChannel[(size_t) k] < 0) liveOff (c, k); sustained.clear(); } }
        else if (cc == 120 || cc == 123) engine.allNotesOff();
        else { ccIn[(size_t) cc] = v; lastCc = cc; }
    }
}
bool KingstonProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (int i = 1; i < l.outputBuses.size(); ++i) if (! l.outputBuses[i].isDisabled() && l.outputBuses[i] != juce::AudioChannelSet::stereo()) return false;
    for (auto& i : l.inputBuses) if (! i.isDisabled() && i != juce::AudioChannelSet::stereo() && i != juce::AudioChannelSet::mono()) return false;
    return true;
}
void KingstonProcessor::prepareToPlay (double sr, int)
{
    rate = sr > 0 ? sr : 44100;
    sampState = 0; sampBuf.assign ((size_t) (rate * kMaxSample), 0.0f); sampPos = 0;
    sustained.reserve (128);
    const auto* c = live.load(); using_ = c; engine.setProject (c);
    engine.prepare (rate);
    recorder.prepare (rate);
}

void KingstonProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    keyboard.processNextMidiBuffer (midi, 0, n, true);
    // sampler por la entrada
    const int st = sampState.load();
    auto sample = [&] (const float* a, const float* b)
    {
        float pk = 0; for (int i = 0; i < n; ++i) pk = juce::jmax (pk, std::abs (a[i]), std::abs (b[i]));
        sampLevel = juce::jmax (pk, sampLevel.load() * 0.93f);
        int s = sampState.load(); if (s == 0) return;
        if (s == 1) { if (pk < 0.02f) return; sampPos = 0; sampState = 2; }
        int at = sampPos.load(); const int room = juce::jmin (n, (int) sampBuf.size() - at);
        for (int i = 0; i < room; ++i) sampBuf[(size_t) (at + i)] = (a[i] + b[i]) * 0.5f;
        sampPos = at + room; if (room < n) { sampState = 0; sampDone = true; }
    };
    if (! sampOut.load() && getTotalNumInputChannels() > 0 && buffer.getNumChannels() > 0) sample (buffer.getReadPointer (0), buffer.getReadPointer (juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels()) - 1));
    juce::ignoreUnused (st);
    buffer.clear();
    if (! poweredOn.load())
    {
        if (wasOn) { engine.stop(); engine.reset(); wasOn = false; uiPlaying = false; for (auto& m : meters) m = 0.0f; peakL = peakR = 0.0f; }
        cmdFifo.reset(); midi.clear(); return;
    }
    wasOn = true;
    // proyecto vigente
    for (;;)
    {
        const auto* c = live.load(); taking = c;
        if (c != live.load()) continue;
        engine.setProject (c); using_ = c; break;
    }
    engine.setRepeat (aRepeat.load());
    {
        const auto s = cmdFifo.read (cmdFifo.getNumReady());
        for (int i = 0; i < s.blockSize1; ++i) run (cmds[(size_t) (s.startIndex1 + i)]);
        for (int i = 0; i < s.blockSize2; ++i) run (cmds[(size_t) (s.startIndex2 + i)]);
    }
    // sincronia con el DAW
    if (auto* ph = getPlayHead(); ph != nullptr && ! juce::JUCEApplicationBase::isStandaloneApp())
        if (const auto pos = ph->getPosition())
        {
            engine.setTempo (pos->getBpm().orFallback (0.0));
            const bool on = pos->getIsPlaying(); const double ppq = pos->getPpqPosition().orFallback (0.0);
            if (on && (! hostWasPlaying || std::abs (ppq - hostNext) > 0.03)) { if (! engine.playing()) engine.play (0); engine.allNotesOff(); engine.locateAbsolute (ppq * kPpq); }
            else if (! on && hostWasPlaying) engine.stop();
            hostWasPlaying = on; hostNext = ppq + (double) n / rate * engine.bpmNow() / 60.0;
        }
    engine.siren = siren.load() || pSiren->get(); engine.delayThrow = delayThrow.load() || pThrow->get();
    const int selNow = sel.load();
    for (int i = 0; i < kChannels; ++i) { engine.setBend (i, i == selNow ? bend.load() * 2 : 0.0f); engine.setMod (i, i == selNow ? mod.load() : 0.0f); }

    auto main = getBusBuffer (buffer, false, 0);
    float *l = main.getWritePointer (0), *r = main.getWritePointer (juce::jmin (1, main.getNumChannels() - 1));
    StemOut so; bool any = false;
    for (int i = 0; i < kChannels && i + 1 < getBusCount (false); ++i)
        if (auto* b = getBus (false, i + 1); b != nullptr && b->isEnabled()) { auto x = getBusBuffer (buffer, false, i + 1); if (x.getNumChannels() >= 2) { so.ch[i][0] = x.getWritePointer (0); so.ch[i][1] = x.getWritePointer (1); any = true; } }
    int at = 0;
    auto render = [&] (int to)
    {
        if (to <= at) return;
        engine.render (l + at, r + at, to - at, any ? &so : nullptr);
        for (auto& c : so.ch) for (auto*& q : c) if (q) q += to - at;
        at = to;
    };
    for (const auto meta : midi) { render (juce::jlimit (at, n, meta.samplePosition)); handleMidi (meta.getMessage(), at); }
    render (n);
    midi.clear();
    {
        const juce::SpinLock::ScopedTryLockType lk (pvLock);
        if (lk.isLocked() && ! pvData.empty())
            for (int i = 0; i < n; ++i) { const auto k = (size_t) pvPos; if (k + 1 >= pvData.size()) { pvData.clear(); break; } const float f = (float) (pvPos - (double) k), v = (pvData[k] + (pvData[k + 1] - pvData[k]) * f) * 0.6f; l[i] += v; r[i] += v; pvPos += pvRate / rate; }
    }
    if (sampOut.load()) sample (l, r);
    recorder.process (main);
    for (int i = 0; i < kChannels; ++i) meters[(size_t) i] = engine.meter (i);
    const float d = std::exp (-(float) n / (float) (rate * 0.25));
    peakL = juce::jmax (main.getMagnitude (0, 0, n), peakL.load() * d); peakR = juce::jmax (main.getMagnitude (juce::jmin (1, main.getNumChannels() - 1), 0, n), peakR.load() * d);
    gainReduction = engine.gainReduction();
    uiPlaying = engine.playing(); uiCount = engine.countIn() > 0; uiTick = engine.tick(); uiPattern = engine.pattern(); uiQueued = engine.queuedPattern(); uiSongStep = engine.currentSongStep();
}

//============================================================================== sonidos del usuario
bool KingstonProcessor::isAudio (const juce::File& f) { return f.hasFileExtension ("wav;mp3;aif;aiff;flac;ogg"); }
bool KingstonProcessor::readAudio (const juce::File& f, std::vector<float>& mono, double& r, double maxSeconds) const
{
    auto& fm = const_cast<juce::AudioFormatManager&> (formats);
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
    if (rd == nullptr || rd->sampleRate <= 0 || rd->lengthInSamples <= 0) return false;
    const int len = (int) juce::jmin (rd->lengthInSamples, (juce::int64) (maxSeconds * rd->sampleRate)), chans = juce::jlimit (1, 2, (int) rd->numChannels);
    juce::AudioBuffer<float> b (chans, len); if (! rd->read (&b, 0, len, 0, true, chans > 1)) return false;
    mono.resize ((size_t) len);
    for (int i = 0; i < len; ++i) mono[(size_t) i] = chans > 1 ? (b.getSample (0, i) + b.getSample (1, i)) * 0.5f : b.getSample (0, i);
    r = rd->sampleRate; return true;
}
void KingstonProcessor::preview (const juce::File& f)
{
    std::vector<float> d; double r = 44100;
    if (isAudio (f)) { if (! readAudio (f, d, r, 12)) return; }
    else { SampleBank b; std::string note; addRomFile (b, "USER", f.getFileName().toStdString(), bytes (f, 64 << 20), note); if (b.names().empty()) return; auto s = b.find (b.names()[0]); d = s->zones[0].data; r = s->zones[0].rate; }
    const juce::SpinLock::ScopedLockType lk (pvLock); std::swap (pvData, d); pvRate = r; pvPos = 0;
}
juce::String KingstonProcessor::addUserSample (const juce::String& name, Sample s)
{
    juce::String full = "USER/" + (name.trim().isEmpty() ? juce::String ("Muestra") : name.trim().replaceCharacters ("/\\\"", "--'")).substring (0, 40), base = full;
    for (int i = 2; userSamples.count (full.toStdString()) > 0; ++i) full = base + " " + juce::String (i);
    s.user = true; userSamples[full.toStdString()] = s;
    auto b = std::make_shared<SampleBank> (*bank); b->add (full.toStdString(), std::move (s)); bank = b;
    return full;
}
bool KingstonProcessor::loadFile (const juce::File& f, int c, juce::String& msg)
{
    if (f.hasFileExtension ("json")) { const bool ok = readJson (f.loadFileAsString(), msg); if (ok) { currentRiddim = -1; msg = "Proyecto abierto: " + f.getFileName(); } return ok; }
    if (f.hasFileExtension ("mid;midi")) return importMidi (f, msg);
    if (f.hasFileExtension ("syx"))
    {
        auto v = parseFmSysex (bytes (f, 1 << 20)); if (v.empty()) { msg = f.getFileName() + " no es un banco de DX7, DX100 ni TX81Z"; return false; }
        edit ([&] (Project& p) { auto& q = p.ch[(size_t) c]; if (q.engine != Engine::FM) { q.engine = Engine::FM; q.engineDefaults(); q.oneShot = false; } q.fm = v[0]; q.name = v[0].name; });
        msg = juce::String ((int) v.size()) + " voces FM en la lista (la primera esta en el canal " + juce::String (c + 1) + ")"; fmBanks.insert (fmBanks.begin(), { f.getFileNameWithoutExtension(), std::move (v) }); return true;
    }
    Sample s;
    if (isAudio (f)) { Zone z; double r; if (! readAudio (f, z.data, r, kMaxSample)) { msg = "No pude leer " + f.getFileName(); return false; } z.rate = (float) r; s.zones.push_back (std::move (z)); }
    else
    {
        SampleBank b; std::string note; addRomFile (b, "USER", f.getFileName().toStdString(), bytes (f, 64 << 20), note);
        if (b.names().empty()) { msg = f.getFileName() + ": " + juce::String (note.empty() ? "formato desconocido" : note); return false; }
        s = *b.find (b.names()[0]);
    }
    const bool brief = (float) s.zones[0].data.size() / s.zones[0].rate < 2.5f || c < 8;
    const auto name = addUserSample (f.getFileNameWithoutExtension(), std::move (s));
    edit ([&] (Project& p)
    {
        auto& q = p.ch[(size_t) c]; const auto old = q; q = Patch(); q.name = f.getFileNameWithoutExtension().substring (0, 24).toStdString(); q.source = name.toStdString(); q.oneShot = brief; q.color = old.color;
        q.volume = old.volume; q.pan = old.pan; q.delaySend = old.delaySend; q.reverbSend = old.reverbSend; q.choke = old.choke; q.k[kRelease] = 0.2f;
    });
    msg = f.getFileName() + " en el canal " + juce::String (c + 1);
    return true;
}

//============================================================================== sampler
void KingstonProcessor::samplerStart()
{
    if (! sampleFromOutput && getTotalNumInputChannels() == 0) { say ("Aqui no hay entrada de audio: elige SALIDA para grabar lo que toca la Kingston, o carga un archivo"); return; }
    sampOut = sampleFromOutput; sampPos = 0; sampState = 1;
}
void KingstonProcessor::samplerStop() { const int s = sampState.exchange (0); if (s == 2 && sampPos.load() > 200) sampDone = true; }
float KingstonProcessor::samplerSeconds() const { return (float) (sampPos.load() / rate); }
void KingstonProcessor::editTake (TakeEdit e)
{
    auto& d = take.data; if (d.empty()) return;
    const auto a = (size_t) (take.start * (float) d.size()), b = juce::jmax (a + 1, (size_t) (take.end * (float) d.size()));
    float pk = 1e-6f; for (size_t i = a; i < b; ++i) pk = juce::jmax (pk, std::abs (d[i]));
    switch (e)
    {
        case TakeEdit::Trim: d = std::vector<float> (d.begin() + (long) a, d.begin() + (long) b); take.start = 0; take.end = 1; break;
        case TakeEdit::Normalise: for (size_t i = a; i < b; ++i) d[i] *= 0.98f / pk; break;
        case TakeEdit::Reverse: std::reverse (d.begin() + (long) a, d.begin() + (long) b); break;
        case TakeEdit::FadeOut: for (size_t i = a; i < b; ++i) d[i] *= 1 - (float) (i - a) / (float) (b - a); break;
        case TakeEdit::Louder: for (size_t i = a; i < b; ++i) d[i] = std::tanh (d[i] * 1.6f); break;
    }
    ++rev;
}
void KingstonProcessor::takeToChannel (int c, juce::String& msg)
{
    if (take.data.empty()) { msg = "Primero graba o carga una muestra"; return; }
    Sample s; Zone z; z.rate = (float) take.rate; const auto n = (float) take.data.size();
    z.data.assign (take.data.begin() + (long) (take.start * n), take.data.begin() + (long) juce::jmax (take.start * n + 1, take.end * n)); s.zones.push_back (std::move (z));
    const auto name = addUserSample (take.name, std::move (s));
    edit ([&] (Project& p) { auto& q = p.ch[(size_t) c]; const auto old = q; q = Patch(); q.name = take.name.substring (0, 24).toStdString(); q.source = name.toStdString(); q.oneShot = true; q.color = old.color; q.volume = old.volume; q.pan = old.pan; q.delaySend = old.delaySend; q.reverbSend = old.reverbSend; });
    msg = take.name + " en el canal " + juce::String (c + 1);
}
void KingstonProcessor::takeFromChannel (juce::String& msg)
{
    const auto& q = patch(); auto s = bank->find (q.source); if (! s) s = modeledBank().find (q.source);
    if (q.engine != Engine::Rompler || ! s || s->zones.empty()) { msg = "Este canal no toca una muestra: usa SALIDA para grabarlo"; return; }
    const Zone* z = &s->zones[0]; for (auto& x : s->zones) if (std::abs (x.root - (float) q.padNote) < std::abs (z->root - (float) q.padNote)) z = &x;
    take.data = z->data; take.rate = z->rate; take.start = 0; take.end = 1; take.name = juce::String (q.name); ++rev; msg = "Editando " + take.name;
}
void KingstonProcessor::chopTake (int slices, juce::String& msg)
{
    auto& d = take.data; if (d.size() < 1000) { msg = "Primero graba o carga una muestra"; return; }
    const auto a = (size_t) (take.start * (float) d.size()), b = (size_t) (take.end * (float) d.size());
    std::vector<size_t> cut { a };
    if (slices > 0) for (int i = 1; i < slices; ++i) cut.push_back (a + (b - a) * (size_t) i / (size_t) slices);
    else
    {
        // por golpes: donde la energia salta sobre la media reciente
        const auto w = (size_t) (take.rate * 0.005); float slow = 0; size_t last = a;
        for (size_t i = a; i + w < b; i += w)
        {
            float e = 0; for (size_t k = i; k < i + w; ++k) e += d[k] * d[k]; e = std::sqrt (e / (float) w);
            if (e > 0.03f && e > slow * 1.8f && (float) (i - last) > take.rate * 0.07 && cut.size() < 16) { cut.push_back (i > 60 ? i - 60 : i); last = i; }
            slow += (e - slow) * 0.12f;
        }
    }
    Sample s;
    for (size_t i = 0; i < cut.size(); ++i)
    {
        Zone z; z.rate = (float) take.rate; z.root = 60.0f + (float) i; const size_t e = i + 1 < cut.size() ? cut[i + 1] : b; if (e <= cut[i] + 8) continue;
        z.data.assign (d.begin() + (long) cut[i], d.begin() + (long) e);
        const size_t f = juce::jmin (z.data.size() / 4, (size_t) (take.rate * 0.003)); for (size_t k = 0; k < f; ++k) z.data[z.data.size() - 1 - k] *= (float) k / (float) f;
        s.zones.push_back (std::move (z));
    }
    const int count = (int) s.zones.size(); const auto name = addUserSample (take.name + " trozos", std::move (s)); const int c = selected();
    edit ([&] (Project& p) { auto& q = p.ch[(size_t) c]; const auto old = q; q = Patch(); q.name = (take.name.substring (0, 16) + " trozos").toStdString(); q.source = name.toStdString(); q.oneShot = true; q.mono = true; q.padNote = 60; q.volume = old.volume; q.pan = old.pan; q.color = old.color; });
    levels = Levels::Pitch;
    msg = juce::String (count) + " trozos: los pads 1-" + juce::String (count) + " (16 LEVELS) y las teclas desde Do central tocan cada uno";
}
bool KingstonProcessor::saveTake (const juce::File& f) const
{
    if (take.data.empty()) return false;
    f.deleteFile(); auto out = f.createOutputStream(); if (out == nullptr) return false;
    juce::WavAudioFormat wav; std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (out.get(), take.rate, 1, 16, {}, 0)); if (w == nullptr) return false;
    out.release(); const auto n = (float) take.data.size(); const auto a = (size_t) (take.start * n), b = (size_t) (take.end * n); const float* p = take.data.data() + a;
    return w->writeFromFloatArrays (&p, 1, (int) (b - a));
}

//============================================================================== MIDI de archivo
bool KingstonProcessor::importMidi (const juce::File& f, juce::String& msg)
{
    juce::FileInputStream in (f); juce::MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in) || mf.getTimeFormat() <= 0) { msg = "No pude leer " + f.getFileName(); return false; }
    const double k = (double) kPpq / mf.getTimeFormat(); double bpm = 0, end = 0;
    struct Part { std::vector<Note> n; double sum = 0; };
    std::map<int, Part> parts; std::array<std::vector<Note>, kChannels> out;
    for (int t = 0; t < mf.getNumTracks(); ++t)
    {
        juce::MidiMessageSequence s (*mf.getTrack (t)); s.updateMatchedPairs();
        for (auto* e : s)
        {
            const auto& m = e->message;
            if (m.isTempoMetaEvent() && bpm == 0 && m.getTempoSecondsPerQuarterNote() > 0) bpm = 60.0 / m.getTempoSecondsPerQuarterNote();
            if (! m.isNoteOn()) continue;
            Note n; n.tick = (int) std::lround (m.getTimeStamp() * k); n.note = m.getNoteNumber(); n.vel = m.getVelocity();
            n.length = juce::jmax (4, e->noteOffObject ? (int) std::lround ((e->noteOffObject->message.getTimeStamp() - m.getTimeStamp()) * k) : 24);
            end = juce::jmax (end, (double) n.tick + 1);
            if (m.getChannel() == 10)
            {
                const int d = n.note, c = d == 35 || d == 36 ? 0 : d == 38 || d == 40 ? 1 : d == 37 || d == 39 ? 2 : d == 42 || d == 44 ? 3 : d == 46 ? 4 : d == 49 || d == 57 ? 7 : d >= 60 ? 5 : 6;
                n.note = proj.ch[(size_t) c].padNote; out[(size_t) c].push_back (n);
            }
            else { auto& p = parts[t * 16 + m.getChannel()]; p.n.push_back (n); p.sum += n.note; }
        }
    }
    if (end <= 0) { msg = f.getFileName() + " no tiene notas"; return false; }
    // muchas partes en canales distintos: cada una en su pista. Si no, la mas grave es el bajo y las demas siguen el orden de la mezcla
    std::set<int> used; for (auto& [i, x] : parts) used.insert ((i - 1) % 16);
    std::vector<Part*> list; for (auto& [i, x] : parts) list.push_back (&x);
    int lost = 0;
    if (parts.size() > 8 && used.size() == parts.size()) for (auto& [i, x] : parts) { auto& v = out[(size_t) ((i - 1) % 16)]; v.insert (v.end(), x.n.begin(), x.n.end()); }
    else
    {
        std::sort (list.begin(), list.end(), [] (Part* a, Part* b) { return a->sum / (double) a->n.size() < b->sum / (double) b->n.size(); });
        static constexpr int order[8] = { 8, 10, 11, 12, 13, 14, 15, 9 };
        for (size_t i = 0; i < list.size(); ++i) if (i < 8) out[(size_t) order[i]] = list[i]->n; else ++lost;
    }
    Pattern q; q.name = f.getFileNameWithoutExtension().substring (0, 20).toStdString(); q.bars = juce::jlimit (1, 64, (int) std::ceil (end / kTicksBar)); q.notes = out;
    edit ([&] (Project& p) { if (bpm > 0) p.bpm = juce::jlimit (30.0, 300.0, std::round (bpm * 100) / 100); p.pats.push_back (q); });
    choosePattern ((int) proj.pats.size() - 1);
    msg = f.getFileName() + ": secuencia nueva de " + juce::String (q.bars) + " compases, " + juce::String ((int) list.size() - lost) + " partes" + (lost ? " (" + juce::String (lost) + " no caben)" : juce::String());
    return true;
}
bool KingstonProcessor::exportMidi (const juce::File& f, juce::String& msg) const
{
    juce::MidiFile mf; mf.setTicksPerQuarterNote (kPpq);
    std::vector<std::pair<int, int>> order;                      // secuencia, tick de inicio
    int at = 0;
    if (songOn && ! proj.song.empty()) for (auto& s : proj.song) for (int r = 0; r < juce::jmax (1, s.repeats); ++r) { const int p = juce::jlimit (0, (int) proj.pats.size() - 1, s.pattern); order.push_back ({ p, at }); at += proj.pats[(size_t) p].length(); }
    else order.push_back ({ editPattern(), 0 });
    juce::MidiMessageSequence meta; meta.addEvent (juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / proj.bpm)), 0); meta.addEvent (juce::MidiMessage::textMetaEvent (3, juce::String (proj.name)), 0); mf.addTrack (meta);
    int count = 0;
    for (int c = 0; c < kChannels; ++c)
    {
        juce::MidiMessageSequence s; s.addEvent (juce::MidiMessage::textMetaEvent (3, juce::String (proj.ch[(size_t) c].name)), 0);
        for (auto& [p, start] : order) for (auto& n : proj.pats[(size_t) p].notes[(size_t) c])
        {
            const int a = start + swungTick (n.tick, proj), b = start + swungTick (n.tick + n.length, proj);
            s.addEvent (juce::MidiMessage::noteOn (c + 1, n.note, (juce::uint8) n.vel), a); s.addEvent (juce::MidiMessage::noteOff (c + 1, n.note), juce::jmax (a + 1, b)); ++count;
        }
        s.updateMatchedPairs(); if (s.getNumEvents() > 1) mf.addTrack (s);
    }
    f.deleteFile(); juce::FileOutputStream out (f);
    if (! out.openedOk() || ! mf.writeTo (out)) { msg = "No pude guardar " + f.getFullPathName(); return false; }
    msg = juce::String (count) + " notas en " + f.getFileName(); return true;
}
bool KingstonProcessor::exportStems (const StemJob& j)
{
    if (exporter != nullptr) return false;
    auto p = proj; for (auto& c : p.ch) c.solo = false;
    exporter = std::make_unique<Exporter>(); exporter->c = compile (p, bank); exporter->job = j; exporter->pattern = editPattern(); exporter->bpm = p.bpm;
    exporter->startThread(); return true;
}
float KingstonProcessor::exportProgress() const { return exporter ? exporter->progress.load() : -1.0f; }

juce::AudioProcessorEditor* KingstonProcessor::createEditor() { return makeKingstonEditor (*this); }

#if ! defined (KINGSTON_EMBEDDED)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KingstonProcessor(); }
#endif
