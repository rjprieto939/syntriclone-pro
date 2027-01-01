#include "seq/BeatProject.h"
#include "seq/PluginSafety.h"
#include "seq/NativeSynths2.h"
#include "seq/Synth.h"
#include "seq/NativeSynths.h"
#include "seq/PluginInstrument.h"
#include "seq/SampleChannel.h"
#include "seq/DrumKit.h"

namespace syntri::seq
{
using namespace juce;

namespace
{
    // Serializacion generica de SynthParams (lista fija de campos)
    struct Field { const char* name; std::function<float& (SynthParams&)> ref; };
    const std::vector<Field>& synthFields()
    {
        static const std::vector<Field> f {
            { "detune2", [] (SynthParams& p) -> float& { return p.detune2; } }, { "mix2", [] (SynthParams& p) -> float& { return p.mix2; } },
            { "cutoff", [] (SynthParams& p) -> float& { return p.cutoff; } }, { "resonance", [] (SynthParams& p) -> float& { return p.resonance; } },
            { "filterEnvAmt", [] (SynthParams& p) -> float& { return p.filterEnvAmt; } }, { "keyTrack", [] (SynthParams& p) -> float& { return p.keyTrack; } },
            { "attack", [] (SynthParams& p) -> float& { return p.attack; } }, { "decay", [] (SynthParams& p) -> float& { return p.decay; } },
            { "sustain", [] (SynthParams& p) -> float& { return p.sustain; } }, { "release", [] (SynthParams& p) -> float& { return p.release; } },
            { "fAttack", [] (SynthParams& p) -> float& { return p.fAttack; } }, { "fDecay", [] (SynthParams& p) -> float& { return p.fDecay; } },
            { "fSustain", [] (SynthParams& p) -> float& { return p.fSustain; } }, { "fRelease", [] (SynthParams& p) -> float& { return p.fRelease; } },
            { "lfoRate", [] (SynthParams& p) -> float& { return p.lfoRate; } }, { "lfoPitch", [] (SynthParams& p) -> float& { return p.lfoPitch; } },
            { "lfoFilter", [] (SynthParams& p) -> float& { return p.lfoFilter; } }, { "glide", [] (SynthParams& p) -> float& { return p.glide; } },
            { "drive", [] (SynthParams& p) -> float& { return p.drive; } }, { "level", [] (SynthParams& p) -> float& { return p.level; } } };
        return f;
    }
}

namespace
{
    /** Guarda una muestra sin archivo de origen (chop, grabacion, editada) junto al proyecto. */
    String writeProjectSample (const AudioBuffer<float>& b, double rate, const File& projectFile, const String& baseName)
    {
        const auto dir = projectFile.getSiblingFile (projectFile.getFileNameWithoutExtension() + " - muestras");
        if (! dir.createDirectory()) return {};
        const auto f = dir.getChildFile (File::createLegalFileName (baseName) + ".wav");
        f.deleteFile();
        std::unique_ptr<OutputStream> os (f.createOutputStream());
        if (os == nullptr) return {};
        WavAudioFormat wav;
        std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, (unsigned int) b.getNumChannels(), 32, {}, 0));
        if (w == nullptr) return {};
        os.release();
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return f.getFullPathName();
    }

    bool readSampleFile (const File& f, AudioFormatManager& fm, AudioBuffer<float>& data, double& rate)
    {
        std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr) return false;
        const int len = (int) std::min<int64> (r->lengthInSamples, (int64) (r->sampleRate * 600.0));
        data.setSize ((int) jlimit (1u, 2u, r->numChannels), len);
        r->read (&data, 0, len, 0, true, true);
        rate = r->sampleRate;
        return true;
    }

    File resolveSample (const String& path, const String& rel, const File& projectFile)
    {
        File f (path);
        if (path.isNotEmpty() && File::isAbsolutePath (path) && f.existsAsFile()) return f;
        if (rel.isNotEmpty()) return projectFile.getParentDirectory().getChildFile (rel);
        return f;
    }
}

void BeatProject::writePads (SequencerEngine& eng, XmlElement& pads, const File& f, bool forceCopy)
{
    auto& sampler = eng.getDrumSampler();
    pads.setAttribute ("reverbSize", (double) sampler.reverbSize.load());
    pads.setAttribute ("reverbDamp", (double) sampler.reverbDamp.load());
    for (int i = 0; i < PadSampler::numPads; ++i)
    {
        const auto p = sampler.getPad (i);
        auto* x = pads.createNewChildElement ("PAD");
        x->setAttribute ("index", i);
        x->setAttribute ("name", p.name);
        String src = p.sourcePath;
        const bool generated = src.startsWith ("synth:") || src.startsWith ("kit:");
        if (p.original == nullptr) x->setAttribute ("empty", true);
        if (p.original != nullptr && ! generated && (forceCopy || src.isEmpty() || ! File (src).existsAsFile()))
        {
            // muestra sin archivo (chop, grabacion, editada) o programa: se guarda junto al archivo
            src = writeProjectSample (*p.original, p.originalRate, f, "pad " + String::charToString ((juce_wchar) ('A' + i / 16)) + String (i % 16 + 1).paddedLeft ('0', 2) + " " + p.name);
            if (src.isNotEmpty() && ! forceCopy) { auto q = p; q.sourcePath = src; sampler.setPad (i, q); }
        }
        x->setAttribute ("file", src);
        if (src.isNotEmpty() && ! src.startsWith ("synth:") && ! src.startsWith ("kit:"))
            x->setAttribute ("rel", File (src).getRelativePathFrom (f.getParentDirectory()));
        x->setAttribute ("tune", (double) p.tune); x->setAttribute ("level", (double) p.level); x->setAttribute ("pan", (double) p.pan);
        x->setAttribute ("attack", (double) p.attackMs); x->setAttribute ("decay", (double) p.decayMs); x->setAttribute ("oneShot", p.oneShot);
        x->setAttribute ("muteGroup", p.muteGroup); x->setAttribute ("poly", p.poly); x->setAttribute ("cutoff", (double) p.cutoff);
        if (sampler.noteGroup[(size_t) i].load() > 0) x->setAttribute ("noteGroup", sampler.noteGroup[(size_t) i].load());
        if (p.startSample > 0) x->setAttribute ("start", p.startSample);
        if (p.endSample > 0) x->setAttribute ("end", p.endSample);
        if (sampler.padMute[(size_t) i].load()) x->setAttribute ("muted", true);
        x->setAttribute ("resonance", (double) p.resonance); x->setAttribute ("filterEnv", (double) p.filterEnv); x->setAttribute ("velToLevel", (double) p.velToLevel);
        x->setAttribute ("srate", (double) p.sampleRateHz); x->setAttribute ("bits", p.bits); x->setAttribute ("reverse", p.reverse);
        x->setAttribute ("send", (double) p.reverbSend);
    }
}

void BeatProject::readPads (SequencerEngine& eng, const XmlElement& pads, const File& f, AudioFormatManager& fm, StringArray& problems)
{
    auto& sampler = eng.getDrumSampler();
    sampler.reverbSize = (float) pads.getDoubleAttribute ("reverbSize", 0.55);
    sampler.reverbDamp = (float) pads.getDoubleAttribute ("reverbDamp", 0.45);
    std::vector<KitSound> kitCache;
    for (auto* x : pads.getChildIterator())
    {
        const int i = x->getIntAttribute ("index");
        if (! isPositiveAndBelow (i, PadSampler::numPads)) continue;
        const auto file = x->getStringAttribute ("file");
        if (file.startsWith ("synth:"))
            loadSynthPad (eng, i, file);
        else if (file.startsWith ("kit:"))
        {
            if (kitCache.empty()) kitCache = makeDefaultKit (44100.0);
            for (auto k : kitCache)
                if (k.pad == i) { sampler.setPadSample (i, std::move (k.data), 44100.0, k.name); auto q = sampler.getPad (i); q.sourcePath = file; sampler.setPad (i, q); }
        }
        else if (file.isNotEmpty())
        {
            String err;
            if (! loadPadSample (eng, i, resolveSample (file, x->getStringAttribute ("rel"), f), fm, err))
                problems.add ("Pad " + String (i + 1) + ": " + file);
        }
        else if (x->getBoolAttribute ("empty"))
        {
            auto e = sampler.getPad (i);
            e.original = nullptr; e.engineData = nullptr; e.sourcePath = {};
            sampler.setPad (i, e);
        }
        auto p = sampler.getPad (i);
        p.name = x->getStringAttribute ("name", p.name);
        p.tune = (float) x->getDoubleAttribute ("tune"); p.level = (float) x->getDoubleAttribute ("level", 1.0);
        p.pan = (float) x->getDoubleAttribute ("pan"); p.attackMs = (float) x->getDoubleAttribute ("attack");
        p.decayMs = (float) x->getDoubleAttribute ("decay"); p.oneShot = x->getBoolAttribute ("oneShot", true);
        p.muteGroup = x->getIntAttribute ("muteGroup"); p.poly = x->getBoolAttribute ("poly", true);
        sampler.noteGroup[(size_t) i] = x->getIntAttribute ("noteGroup", 0);
        p.startSample = x->getIntAttribute ("start", 0);
        p.endSample = x->getIntAttribute ("end", 0);
        sampler.padMute[(size_t) i] = x->getBoolAttribute ("muted", false);
        p.cutoff = (float) x->getDoubleAttribute ("cutoff", 20000.0); p.resonance = (float) x->getDoubleAttribute ("resonance");
        p.filterEnv = (float) x->getDoubleAttribute ("filterEnv"); p.velToLevel = (float) x->getDoubleAttribute ("velToLevel", 1.0);
        p.sampleRateHz = (float) x->getDoubleAttribute ("srate"); p.bits = x->getIntAttribute ("bits"); p.reverse = x->getBoolAttribute ("reverse");
        p.reverbSend = (float) x->getDoubleAttribute ("send");
        sampler.setPad (i, p);
    }
}

bool BeatProject::saveProgram (SequencerEngine& eng, const File& f, String& error)
{
    XmlElement root ("XSTUDIO_PROGRAM");
    root.setAttribute ("version", 1);
    root.setAttribute ("name", f.getFileNameWithoutExtension());
    // el programa lleva sus propias copias de las muestras (carpeta "<nombre> - muestras")
    f.getSiblingFile (f.getFileNameWithoutExtension() + " - muestras").deleteRecursively();
    writePads (eng, *root.createNewChildElement ("PADS"), f, true);
    if (! root.writeTo (f)) { error = "No se pudo escribir " + f.getFullPathName(); return false; }
    return true;
}

bool BeatProject::loadProgram (SequencerEngine& eng, const File& f, AudioFormatManager& fm, String& error)
{
    auto root = parseXML (f);
    if (root == nullptr || ! root->hasTagName ("XSTUDIO_PROGRAM")) { error = "No es un programa de XStudio: " + f.getFileName(); return false; }
    StringArray problems;
    if (auto* pads = root->getChildByName ("PADS")) readPads (eng, *pads, f, fm, problems);
    if (! problems.isEmpty()) error = "Muestras no encontradas:\n" + problems.joinIntoString ("\n");
    return true;
}

File BeatProject::programDir()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("SyntriClonePro").getChildFile ("Programas");
}

File BeatProject::kitLibraryDir()
{
    const auto e = SystemStats::getEnvironmentVariable ("XSTUDIO_KITS", {});
    return e.isNotEmpty() ? File (e) : File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("XStudio").getChildFile ("Kits XStudio");
}

Array<File> BeatProject::kitLibraryPrograms()
{
    auto v = kitLibraryDir().getChildFile ("Programas").findChildFiles (File::findFiles, false, "*.xsprog");
    std::sort (v.begin(), v.end(), [] (const File& a, const File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
    return v;
}

bool BeatProject::loadPadSample (SequencerEngine& eng, int pad, const File& f, AudioFormatManager& fm, String& error)
{
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr)
    {
        error = "Formato no soportado: " + f.getFileName();
        return false;
    }
    const int len = (int) std::min<int64> (r->lengthInSamples, (int64) (r->sampleRate * 120.0)); // hasta 2 minutos por pad
    AudioBuffer<float> data ((int) jlimit (1u, 2u, r->numChannels), len);
    r->read (&data, 0, len, 0, true, true);
    auto& s = eng.getDrumSampler();
    s.setPadSample (pad, std::move (data), r->sampleRate, f.getFileNameWithoutExtension());
    auto p = s.getPad (pad);
    p.sourcePath = f.getFullPathName();
    s.setPad (pad, p);
    return true;
}

bool BeatProject::loadSynthPad (SequencerEngine& eng, int pad, const String& source)
{
    if (! source.startsWith ("synth:")) return false;
    StringArray parts;
    parts.addTokens (source.substring (6), "|", {});
    if (parts.size() < 3) return false;
    auto inst = createNativeSynth (parts[0]);
    auto* dm = dynamic_cast<DrumMachine*> (inst.get());
    if (dm == nullptr) return false;
    dm->applyPreset (parts[1]);
    const int drum = jlimit (0, (int) DrumMachine::numDrums - 1, parts[2].getIntValue());
    const double rate = 44100.0;
    auto& s = eng.getDrumSampler();
    const String shortModel = parts[0].substring (2);
    s.setPadSample (pad, dm->renderHit (drum, rate), rate, shortModel + " " + DrumMachine::drumName (drum));
    auto p = s.getPad (pad);
    p.sourcePath = source;
    p.muteGroup = (drum == DrumMachine::closedHat || drum == DrumMachine::openHat) ? 1 : 0; // cerrado corta al abierto
    s.setPad (pad, p);
    return true;
}

void BeatProject::loadDrumKitToPads (SequencerEngine& eng, const String& typeId, const String& preset, int firstPad)
{
    const auto layout = DrumMachine::padLayout();
    for (int i = 0; i < 16 && firstPad + i < PadSampler::numPads; ++i)
        loadSynthPad (eng, firstPad + i, "synth:" + typeId + "|" + preset + "|" + String (layout[(size_t) i]));
}

bool BeatProject::save (const SequencerEngine& eng, const File& f, String& error)
{
    XmlElement root ("SYNTRICLONE_BEAT");
    root.setAttribute ("version", 1);
    root.setAttribute ("bpm", eng.getTempo());
    root.setAttribute ("engine", (int) eng.getEngineSpec().model);
    root.setAttribute ("linear60", eng.getEngineSpec().model == EngineModel::model60 && ! eng.getEngineSpec().nonLinear);
    root.setAttribute ("tc", (int) eng.timingCorrect.division);
    root.setAttribute ("colour", (double) eng.engineColour.load());
    if (eng.fxText[0].isNotEmpty()) root.setAttribute ("padsFx", eng.fxText[0]);
    if (eng.fxText[64].isNotEmpty()) root.setAttribute ("masterFx", eng.fxText[64]);
    root.setAttribute ("swing", eng.timingCorrect.swing);
    root.setAttribute ("strength", eng.timingCorrect.strength);
    root.setAttribute ("current", eng.getCurrentSequence());
    root.setAttribute ("songMode", eng.songMode.load());

    // Mixer de la MPC (todos los canales, incluido el de pads) y mute/solo de cada pad
    auto* mx = root.createNewChildElement ("MIXER");
    for (int i = 0; i < jmin (eng.getNumInstruments(), SequencerEngine::maxChannels); ++i)
    {
        auto* x = mx->createNewChildElement ("STRIP");
        x->setAttribute ("ch", i);
        x->setAttribute ("vol", (double) eng.channelVolume[(size_t) i].load());
        x->setAttribute ("pan", (double) eng.channelPan[(size_t) i].load());
        x->setAttribute ("mute", eng.channelMute[(size_t) i].load());
        x->setAttribute ("solo", eng.channelSolo[(size_t) i].load());
        const auto& q = eng.channelEq[(size_t) i];
        x->setAttribute ("eqLow", (double) q.lowDb.load()); x->setAttribute ("eqMid", (double) q.midDb.load());
        x->setAttribute ("eqHz", (double) q.midHz.load()); x->setAttribute ("eqHigh", (double) q.highDb.load());
    }
    {
        String pm, ps;
        auto& smp = eng.getDrumSampler();
        for (int p = 0; p < PadSampler::numPads; ++p) { pm << (smp.padMute[(size_t) p].load() ? "1" : "0"); ps << (smp.padSolo[(size_t) p].load() ? "1" : "0"); }
        mx->setAttribute ("padMute", pm);
        mx->setAttribute ("padSolo", ps);
    }
    auto* chans = root.createNewChildElement ("CHANNELS");
    for (int i = 1; i < eng.getNumInstruments(); ++i)
    {
        auto* inst = eng.getInstrument (i);
        auto* x = chans->createNewChildElement ("CHANNEL");
        if (i < SequencerEngine::maxChannels)
        {
            x->setAttribute ("vol", (double) eng.channelVolume[(size_t) i].load());
            x->setAttribute ("pan", (double) eng.channelPan[(size_t) i].load());
            x->setAttribute ("mixTrack", eng.channelMixTrack[(size_t) i].load());
            if (eng.channelPitch[(size_t) i].load() != 0) x->setAttribute ("pitch", eng.channelPitch[(size_t) i].load());
            if (eng.channelColour[(size_t) i] != 0) x->setAttribute ("chColour", String::toHexString ((int) eng.channelColour[(size_t) i]));
            if (eng.fxText[(size_t) i].isNotEmpty()) x->setAttribute ("fx", eng.fxText[(size_t) i]);
        }
        if (auto* s = dynamic_cast<SubSynth*> (inst))
        {
            x->setAttribute ("type", "synth");
            x->setAttribute ("preset", s->presetName);
            auto p = s->getParams();
            x->setAttribute ("wave1", p.wave1); x->setAttribute ("wave2", p.wave2); x->setAttribute ("octave2", p.octave2); x->setAttribute ("mono", p.mono);
            for (auto& fl : synthFields()) x->setAttribute (fl.name, (double) fl.ref (p));
        }
        else if (auto* ps = dynamic_cast<ParamInstrument*> (inst))
        {
            x->setAttribute ("type", "native");
            x->setAttribute ("synth", ps->getTypeId());
            x->setAttribute ("preset", ps->presetName);
            for (int i = 0; i < ps->numParams(); ++i)
                x->setAttribute ("p_" + ps->getParamInfo()[(size_t) i].id, (double) ps->get (i));
            if (const auto extra = ps->getExtraState(); extra.isNotEmpty()) x->setAttribute ("extra", extra);
            if (auto* sc = dynamic_cast<SampleChannel*> (ps))
                if (auto smp = sc->getSample())
                {
                    String path = sc->samplePath;
                    if (path.isEmpty() || ! File (path).existsAsFile())
                        path = writeProjectSample (*smp, sc->getSampleRate(), f, "canal " + String (i).paddedLeft ('0', 2) + " " + sc->sampleName);
                    x->setAttribute ("sampleName", sc->sampleName);
                    x->setAttribute ("sampleFile", path);
                    x->setAttribute ("sampleRel", File (path).getRelativePathFrom (f.getParentDirectory()));
                }
        }
        else if (auto* pi = dynamic_cast<PluginInstrument*> (inst))
        {
            x->setAttribute ("type", "vsti");
            x->addChildElement (pi->getPlugin().getPluginDescription().createXml().release());
            MemoryBlock mb;
            pi->getPlugin().getStateInformation (mb);
            x->setAttribute ("state", mb.toBase64Encoding());
        }
    }

    writePads (const_cast<SequencerEngine&> (eng), *root.createNewChildElement ("PADS"), f, false);

    auto* seqs = root.createNewChildElement ("SEQUENCES");
    for (auto& s : eng.getSequences())
    {
        auto* x = seqs->createNewChildElement ("SEQUENCE");
        x->setAttribute ("name", s.name); x->setAttribute ("bars", s.bars); x->setAttribute ("bpb", s.beatsPerBar); if (s.colour != 0) x->setAttribute ("colour", String::toHexString ((int) s.colour));
        x->setAttribute ("bpm", s.bpm); x->setAttribute ("loop", s.loop);
        for (auto& t : s.tracks)
        {
            auto* tx = x->createNewChildElement ("TRACK");
            tx->setAttribute ("name", t.name); tx->setAttribute ("mute", t.mute); tx->setAttribute ("solo", t.solo);
            String notes;
            for (auto& n : t.notes)
                notes << n.tick << "," << n.length << "," << n.note << "," << n.velocity << (n.tune != 0 || n.muted ? "," + String (n.tune) : String())
                      << (n.muted ? ",1" : "") << ";";
            tx->setAttribute ("notes", notes);
        }
        for (auto& a : s.automation)
        {
            auto* ax = x->createNewChildElement ("AUTO");
            ax->setAttribute ("channel", a.channel);
            ax->setAttribute ("param", a.param);
            String pts;
            for (auto& [t, val] : a.points) pts << t << "," << String (val, 5) << ";";
            ax->setAttribute ("points", pts);
        }
    }
    // Grooves: plantillas propias (las de fabrica se regeneran) y groove de cada canal, por nombre
    auto* gx = root.createNewChildElement ("GROOVES");
    for (auto& g : eng.grooves)
    {
        if (g.factory) continue;
        auto* x = gx->createNewChildElement ("GROOVE");
        x->setAttribute ("name", g.name);
        x->setAttribute ("desc", g.description);
        x->setAttribute ("steps", g.stepsPerBar);
        x->setAttribute ("bars", g.bars);
        x->setAttribute ("ppq", g.machinePPQ);
        StringArray o, vv;
        for (auto f : g.offset) o.add (String (f, 4));
        for (auto f : g.velocity) vv.add (String (f, 4));
        x->setAttribute ("offsets", o.joinIntoString (","));
        x->setAttribute ("vels", vv.joinIntoString (","));
    }
    for (int c = 0; c < SequencerEngine::maxChannels; ++c)
    {
        const auto& st = eng.channelGroove[(size_t) c];
        if (! isPositiveAndBelow (st.groove, (int) eng.grooves.size())) continue;
        auto* x = gx->createNewChildElement ("CHANNEL");
        x->setAttribute ("channel", c);
        x->setAttribute ("groove", eng.grooves[(size_t) st.groove].name);
        x->setAttribute ("amount", st.amount);
        x->setAttribute ("vel", st.velAmount);
    }
    auto* song = root.createNewChildElement ("SONG");
    song->setAttribute ("bucle", eng.getSong().loop); song->setAttribute ("bucleA", eng.getSong().loopStart); song->setAttribute ("bucleB", eng.getSong().loopEnd);
    for (int t = 0; t < (int) eng.getSong().trackLoop.size(); ++t)
        if (const auto& l = eng.getSong().trackLoop[(size_t) t]; l.end > l.start) { auto* x = song->createNewChildElement ("TRACKLOOP"); x->setAttribute ("track", t); x->setAttribute ("on", l.on); x->setAttribute ("a", l.start); x->setAttribute ("b", l.end); }
    song->setAttribute ("tracks", eng.getSong().numTracks);
    song->setAttribute ("structure", eng.getSong().structure);
    song->setAttribute ("showSections", eng.getSong().showSections);
    for (auto& s : eng.getSong().sections)
    {
        auto* x = song->createNewChildElement ("SECTION");
        x->setAttribute ("name", s.name);
        x->setAttribute ("bar", s.startBar);
        x->setAttribute ("bars", s.bars);
    }
    for (auto& c : eng.getSong().clips)
    {
        auto* x = song->createNewChildElement ("CLIP");
        x->setAttribute ("seq", c.sequence); x->setAttribute ("track", c.track);
        x->setAttribute ("startT", c.start); x->setAttribute ("lenT", c.length); x->setAttribute ("offT", c.offset);
        x->setAttribute ("channel", c.channel); x->setAttribute ("note", c.note);
        if (c.groove == -1) x->setAttribute ("groove", "-");
        else if (isPositiveAndBelow (c.groove, (int) eng.grooves.size())) x->setAttribute ("groove", eng.grooves[(size_t) c.groove].name);
        x->setAttribute ("grooveAmt", c.grooveAmount);
    }
    for (auto& a : eng.getSong().automation)
    {
        auto* ax = song->createNewChildElement ("AUTO");
        ax->setAttribute ("channel", a.channel);
        ax->setAttribute ("param", a.param);
        String pts;
        for (auto& [t, val] : a.points) pts << t << "," << String (val, 5) << ";";
        ax->setAttribute ("points", pts);
    }
    String mutes;
    for (bool m : eng.getSong().trackMute) mutes << (m ? "1" : "0");
    song->setAttribute ("mutes", mutes);
    String solos, vols, padCols;
    for (bool m : eng.getSong().trackSolo) solos << (m ? "1" : "0");
    for (float v : eng.getSong().trackVol) vols << String (v, 3) << " ";
    for (auto c : eng.padColour) padCols << String::toHexString ((int) c) << " ";
    song->setAttribute ("solos", solos);
    song->setAttribute ("vols", vols.trim());
    song->setAttribute ("padColours", padCols.trim());
    StringArray names;
    for (auto& n : eng.getSong().trackNames) names.add (n.replace ("|", "/"));
    song->setAttribute ("names", names.joinIntoString ("|"));

    if (! root.writeTo (f))
    {
        error = "No se pudo guardar " + f.getFullPathName();
        return false;
    }
    return true;
}

bool BeatProject::load (SequencerEngine& eng, const File& f, AudioFormatManager& fm, MakePlugin makePlugin, String& error)
{
    auto root = XmlDocument::parse (f);
    if (root == nullptr || ! root->hasTagName ("SYNTRICLONE_BEAT"))
    {
        error = "No es un proyecto de la vista Crear: " + f.getFileName();
        return false;
    }
    eng.stop();
    eng.resetInstruments();
    StringArray problems;
    eng.setEngineModel ((EngineModel) root->getIntAttribute ("engine"), root->getBoolAttribute ("linear60"));
    eng.timingCorrect.division = (Division) root->getIntAttribute ("tc", (int) Division::q16);
    eng.engineColour = (float) root->getDoubleAttribute ("colour", 1.0);
    for (auto& t : eng.fxText) t = {};
    eng.fxText[0] = root->getStringAttribute ("padsFx");
    eng.fxText[64] = root->getStringAttribute ("masterFx");
    eng.timingCorrect.swing = root->getIntAttribute ("swing", 50);
    eng.timingCorrect.strength = root->getIntAttribute ("strength", 100);

    // Canales (el canal 0 siempre es el sampler de pads)
    if (auto* chans = root->getChildByName ("CHANNELS"))
        for (auto* x : chans->getChildIterator())
        {
            if (x->getStringAttribute ("type") == "synth")
            {
                auto s = std::make_unique<SubSynth>();
                SynthParams p;
                p.wave1 = x->getIntAttribute ("wave1", 1); p.wave2 = x->getIntAttribute ("wave2", 2);
                p.octave2 = x->getIntAttribute ("octave2"); p.mono = x->getBoolAttribute ("mono");
                for (auto& fl : synthFields()) fl.ref (p) = (float) x->getDoubleAttribute (fl.name, fl.ref (p));
                s->setParams (p);
                s->presetName = x->getStringAttribute ("preset", "Init");
                eng.addInstrument (std::move (s));
            }
            else if (x->getStringAttribute ("type") == "native")
            {
                auto ps = createNativeSynth (x->getStringAttribute ("synth"));
                if (ps == nullptr)
                {
                    problems.add ("Sinte nativo desconocido: " + x->getStringAttribute ("synth"));
                    eng.addInstrument (std::make_unique<SubSynth>());
                    continue;
                }
                ps->presetName = x->getStringAttribute ("preset", "Init");
                for (int i = 0; i < ps->numParams(); ++i)
                {
                    const auto& id = ps->getParamInfo()[(size_t) i].id;
                    if (x->hasAttribute ("p_" + id))
                        ps->set (i, (float) x->getDoubleAttribute ("p_" + id));
                }
                if (x->hasAttribute ("extra")) ps->setExtraState (x->getStringAttribute ("extra"));
                if (auto* sc = dynamic_cast<SampleChannel*> (ps.get()); sc != nullptr && x->hasAttribute ("sampleFile"))
                {
                    const auto sf = resolveSample (x->getStringAttribute ("sampleFile"), x->getStringAttribute ("sampleRel"), f);
                    AudioBuffer<float> data;
                    double rate = 44100.0;
                    if (readSampleFile (sf, fm, data, rate))
                        sc->setSample (std::move (data), rate, x->getStringAttribute ("sampleName", sf.getFileNameWithoutExtension()), sf.getFullPathName());
                    else
                        problems.add ("Muestra del canal no encontrada: " + sf.getFullPathName());
                }
                eng.addInstrument (std::move (ps));
            }
            else if (x->getStringAttribute ("type") == "vsti" && makePlugin)
            {
                PluginDescription d;
                String err;
                std::unique_ptr<AudioPluginInstance> inst;
                if (auto* dx = x->getChildByName ("PLUGIN"); dx != nullptr && d.loadFromXml (*dx))
                    inst = makePlugin (d, err);
                if (inst == nullptr)
                {
                    problems.add ("VSTi no disponible: " + d.name + " " + err);
                    eng.addInstrument (std::make_unique<SubSynth>()); // mantiene la numeracion de canales
                    continue;
                }
                MemoryBlock mb;
                if (mb.fromBase64Encoding (x->getStringAttribute ("state")))
                {
                    pluginsafety::Marker mk ("restaurar el estado de", d);
                    if (! pluginsafety::guarded ([&] { inst->setStateInformation (mb.getData(), (int) mb.getSize()); }))
                        problems.add ("El VSTi " + d.name + " fallo al restaurar su estado (se cargo con sus valores por defecto)");
                }
                eng.addInstrument (std::make_unique<PluginInstrument> (std::move (inst)));
            }
        }
    for (int i = 0; i < SequencerEngine::maxChannels; ++i) { eng.channelVolume[(size_t) i] = 1.0f; eng.channelPan[(size_t) i] = 0.0f; eng.channelMixTrack[(size_t) i] = 0; eng.channelPitch[(size_t) i] = 0; eng.channelColour[(size_t) i] = 0; }
    if (auto* chans = root->getChildByName ("CHANNELS"))
    {
        int ci = 1;
        for (auto* x : chans->getChildIterator())
        {
            if (ci < SequencerEngine::maxChannels)
            {
                eng.channelVolume[(size_t) ci] = (float) x->getDoubleAttribute ("vol", 1.0);
                eng.channelPan[(size_t) ci] = (float) x->getDoubleAttribute ("pan", 0.0);
                eng.channelMixTrack[(size_t) ci] = x->getIntAttribute ("mixTrack", 0);
                eng.channelPitch[(size_t) ci] = jlimit (-24, 24, x->getIntAttribute ("pitch", 0));
                eng.channelColour[(size_t) ci] = (uint32) x->getStringAttribute ("chColour", "0").getHexValue32();
                eng.fxText[(size_t) ci] = x->getStringAttribute ("fx");
            }
            ++ci;
        }
    }

    for (int i = 0; i < SequencerEngine::maxChannels; ++i)
    {
        eng.channelMute[(size_t) i] = false; eng.channelSolo[(size_t) i] = false;
        auto& q = eng.channelEq[(size_t) i];
        q.lowDb = 0.0f; q.midDb = 0.0f; q.midHz = 1000.0f; q.highDb = 0.0f;
    }
    for (auto& m : eng.getDrumSampler().padMute) m = false;
    for (auto& m : eng.getDrumSampler().padSolo) m = false;
    if (auto* mx = root->getChildByName ("MIXER"))
    {
        for (auto* x : mx->getChildWithTagNameIterator ("STRIP"))
        {
            const int i = x->getIntAttribute ("ch", -1);
            if (! isPositiveAndBelow (i, SequencerEngine::maxChannels)) continue;
            eng.channelVolume[(size_t) i] = (float) x->getDoubleAttribute ("vol", 1.0);
            eng.channelPan[(size_t) i] = (float) x->getDoubleAttribute ("pan", 0.0);
            eng.channelMute[(size_t) i] = x->getBoolAttribute ("mute");
            eng.channelSolo[(size_t) i] = x->getBoolAttribute ("solo");
            auto& q = eng.channelEq[(size_t) i];
            q.lowDb = (float) x->getDoubleAttribute ("eqLow"); q.midDb = (float) x->getDoubleAttribute ("eqMid");
            q.midHz = (float) x->getDoubleAttribute ("eqHz", 1000.0); q.highDb = (float) x->getDoubleAttribute ("eqHigh");
        }
        const auto pm = mx->getStringAttribute ("padMute"), ps = mx->getStringAttribute ("padSolo");
        for (int p = 0; p < PadSampler::numPads; ++p)
        {
            eng.getDrumSampler().padMute[(size_t) p] = p < pm.length() && pm[p] == '1';
            eng.getDrumSampler().padSolo[(size_t) p] = p < ps.length() && ps[p] == '1';
        }
    }

    if (auto* pads = root->getChildByName ("PADS"))
        readPads (eng, *pads, f, fm, problems);

    auto& v = eng.edit();
    v.clear();
    if (auto* seqs = root->getChildByName ("SEQUENCES"))
        for (auto* x : seqs->getChildIterator())
        {
            Sequence s;
            s.name = x->getStringAttribute ("name"); s.bars = x->getIntAttribute ("bars", 2); s.beatsPerBar = x->getIntAttribute ("bpb", 4); s.colour = (uint32) x->getStringAttribute ("colour", "0").getHexValue32();
            s.bpm = x->getDoubleAttribute ("bpm", 90.0); s.loop = x->getBoolAttribute ("loop", true);
            for (auto* ax : x->getChildWithTagNameIterator ("AUTO"))
            {
                SeqAutomation a;
                a.channel = ax->getIntAttribute ("channel", 1);
                a.param = ax->getStringAttribute ("param");
                StringArray items;
                items.addTokens (ax->getStringAttribute ("points"), ";", {});
                for (auto& it : items)
                    if (it.contains (","))
                        a.points.push_back ({ it.upToFirstOccurrenceOf (",", false, false).getLargeIntValue(),
                                              (float) it.fromFirstOccurrenceOf (",", false, false).getDoubleValue() });
                s.automation.push_back (a);
            }
            for (auto* tx : x->getChildWithTagNameIterator ("TRACK"))
            {
                Track t;
                t.name = tx->getStringAttribute ("name"); t.mute = tx->getBoolAttribute ("mute"); t.solo = tx->getBoolAttribute ("solo");
                StringArray items;
                items.addTokens (tx->getStringAttribute ("notes"), ";", {});
                for (auto& it : items)
                {
                    StringArray f4;
                    f4.addTokens (it, ",", {});
                    if (f4.size() < 4) continue;
                    Note n;
                    n.tick = f4[0].getLargeIntValue(); n.length = f4[1].getIntValue(); n.note = f4[2].getIntValue(); n.velocity = f4[3].getIntValue();
                    if (f4.size() > 4) n.tune = f4[4].getIntValue();
                    if (f4.size() > 5) n.muted = f4[5].getIntValue() != 0;
                    n.id = eng.nextNoteId();
                    t.notes.push_back (n);
                }
                s.tracks.push_back (t);
            }
            v.push_back (s);
        }
    if (v.empty()) v.push_back (Sequence());

    eng.grooves = factoryGrooves();
    eng.channelGroove.fill (GrooveSetting());
    auto grooveIndex = [&eng] (const String& name) {
        for (int i = 0; i < (int) eng.grooves.size(); ++i)
            if (eng.grooves[(size_t) i].name == name) return i;
        return -1;
    };
    if (auto* gx = root->getChildByName ("GROOVES"))
    {
        for (auto* x : gx->getChildWithTagNameIterator ("GROOVE"))
        {
            Groove g;
            g.name = x->getStringAttribute ("name");
            g.description = x->getStringAttribute ("desc");
            g.stepsPerBar = jlimit (1, 64, x->getIntAttribute ("steps", 16));
            g.bars = jlimit (1, 8, x->getIntAttribute ("bars", 1));
            g.machinePPQ = x->getIntAttribute ("ppq");
            StringArray o, vv;
            o.addTokens (x->getStringAttribute ("offsets"), ",", {});
            vv.addTokens (x->getStringAttribute ("vels"), ",", {});
            for (auto& t : o) g.offset.push_back (t.getFloatValue());
            for (auto& t : vv) g.velocity.push_back (t.getFloatValue());
            g.offset.resize ((size_t) g.numSteps(), 0.0f);
            g.velocity.resize ((size_t) g.numSteps(), 1.0f);
            if (grooveIndex (g.name) < 0) eng.grooves.push_back (g);
        }
        for (auto* x : gx->getChildWithTagNameIterator ("CHANNEL"))
        {
            const int c = x->getIntAttribute ("channel", -1);
            if (! isPositiveAndBelow (c, SequencerEngine::maxChannels)) continue;
            eng.channelGroove[(size_t) c] = { grooveIndex (x->getStringAttribute ("groove")), (float) x->getDoubleAttribute ("amount", 1.0),
                                              (float) x->getDoubleAttribute ("vel", 0.5) };
        }
    }
    auto& song = eng.editSong();
    song = Song();
    if (auto* sx = root->getChildByName ("SONG"))
    {
        song.loop = sx->getBoolAttribute ("bucle", true); song.loopStart = jmax (0, sx->getIntAttribute ("bucleA")); song.loopEnd = jmax (0, sx->getIntAttribute ("bucleB"));
        for (auto* x : sx->getChildWithTagNameIterator ("TRACKLOOP"))
            if (const int t = x->getIntAttribute ("track", -1); isPositiveAndBelow (t, (int) song.trackLoop.size())) song.trackLoop[(size_t) t] = { x->getBoolAttribute ("on"), jmax (0, x->getIntAttribute ("a")), jmax (0, x->getIntAttribute ("b")) };
        song.numTracks = jlimit (1, 64, sx->getIntAttribute ("tracks", 16));
        song.structure = sx->getStringAttribute ("structure");
        song.showSections = sx->getBoolAttribute ("showSections", true);
        song.sections.clear();
        for (auto* x : sx->getChildWithTagNameIterator ("SECTION"))
            song.sections.push_back ({ x->getStringAttribute ("name"), jmax (0, x->getIntAttribute ("bar")), jmax (1, x->getIntAttribute ("bars", 8)) });
        for (auto* x : sx->getChildWithTagNameIterator ("CLIP"))
        {
            PlaylistClip c;
            c.sequence = x->getIntAttribute ("seq");
            c.track = x->getIntAttribute ("track");
            if (x->hasAttribute ("startT"))
            {
                c.start = x->getIntAttribute ("startT");
                c.length = jmax (1, x->getIntAttribute ("lenT", ticksPerBar4_4));
                c.offset = x->getIntAttribute ("offT");
            }
            else // proyectos antiguos: en compases
            {
                c.start = x->getIntAttribute ("start") * ticksPerBar4_4;
                c.length = jmax (1, x->getIntAttribute ("len", 1)) * ticksPerBar4_4;
            }
            c.channel = x->getIntAttribute ("channel", -1);
            c.note = x->getIntAttribute ("note", -1);
            const auto gname = x->getStringAttribute ("groove");
            c.groove = gname == "-" ? -1 : gname.isEmpty() ? -2 : grooveIndex (gname);
            if (c.groove == -1 && gname != "-") c.groove = -2; // plantilla no encontrada: la del canal
            c.grooveAmount = (float) x->getDoubleAttribute ("grooveAmt", 1.0);
            c.id = eng.nextClipId();
            song.clips.push_back (c);
        }
        for (auto* ax : sx->getChildWithTagNameIterator ("AUTO"))
        {
            SeqAutomation a;
            a.channel = ax->getIntAttribute ("channel", 1);
            a.param = ax->getStringAttribute ("param");
            StringArray items;
            items.addTokens (ax->getStringAttribute ("points"), ";", {});
            for (auto& it : items)
                if (it.contains (","))
                    a.points.push_back ({ it.upToFirstOccurrenceOf (",", false, false).getLargeIntValue(),
                                          (float) it.fromFirstOccurrenceOf (",", false, false).getDoubleValue() });
            song.automation.push_back (a);
        }
        const auto m = sx->getStringAttribute ("mutes");
        for (int i = 0; i < m.length() && i < (int) song.trackMute.size(); ++i) song.trackMute[(size_t) i] = m[i] == '1';
        const auto so = sx->getStringAttribute ("solos");
        for (int i = 0; i < so.length() && i < (int) song.trackSolo.size(); ++i) song.trackSolo[(size_t) i] = so[i] == '1';
        const auto vl = StringArray::fromTokens (sx->getStringAttribute ("vols"), " ", {}), pc = StringArray::fromTokens (sx->getStringAttribute ("padColours"), " ", {});
        for (int i = 0; i < vl.size() && i < (int) song.trackVol.size(); ++i) song.trackVol[(size_t) i] = jlimit (0.0f, 1.27f, vl[i].getFloatValue());
        for (int i = 0; i < 64; ++i) eng.padColour[(size_t) i] = i < pc.size() ? (uint32) pc[i].getHexValue32() : 0u;
        StringArray names;
        names.addTokens (sx->getStringAttribute ("names"), "|", {});
        for (int i = 0; i < names.size() && i < (int) song.trackNames.size(); ++i) song.trackNames[(size_t) i] = names[i];
    }
    eng.songMode = root->getBoolAttribute ("songMode");
    eng.setCurrentSequence (jlimit (0, (int) v.size() - 1, root->getIntAttribute ("current")));
    eng.setTempo (root->getDoubleAttribute ("bpm", 90.0));
    eng.commit();
    eng.sendChangeMessage();
    if (! problems.isEmpty())
        error = problems.joinIntoString ("\n");
    return true;
}
}
