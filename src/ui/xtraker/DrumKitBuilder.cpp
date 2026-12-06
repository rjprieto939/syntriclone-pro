#include "ui/xtraker/DrumKitBuilder.h"
#include "ui/CreateView.h"
#include "seq/SampleChannel.h"
#include "core/XtrakerEngine.h"

namespace syntri::drumkit
{
using namespace juce;
using namespace seq;

std::vector<Part> partsFromResult (const var& r)
{
    std::vector<Part> out;
    if (auto* a = r["parts"].getArray())
        for (auto& p : *a)
        {
            Part part;
            part.id = p["id"].toString();
            part.name = p["name"].toString();
            part.gmNote = (int) p.getProperty ("gm", 36);
            part.audio = File (p["path"].toString());
            part.rmsDb = (float) (double) p.getProperty ("rmsDb", -90.0);
            if (auto* h = p["hits"].getArray())
                for (auto& x : *h) part.hits.push_back ({ (double) x["t"], jlimit (1, 127, (int) x["vel"]) });
            out.push_back (std::move (part));
        }
    return out;
}

AudioBuffer<float> oneShot (const Part& part, double& rate)
{
    AudioBuffer<float> full;
    if (! xtk::readAudio (part.audio, full, rate) || part.hits.empty()) return {};
    // el golpe mas fuerte entre los de velocidad alta (el sonido mas limpio de la pieza)
    size_t best = 0;
    for (size_t i = 0; i < part.hits.size(); ++i) if (part.hits[i].second > part.hits[best].second) best = i;
    const double maxLen = part.id == "crash" || part.id == "ride" ? 2.5 : part.id == "hihat" ? 0.6 : part.id == "toms" ? 1.2 : 0.9;
    const double t = part.hits[best].first;
    const double next = best + 1 < part.hits.size() ? part.hits[best + 1].first : t + maxLen;
    const int s0 = jlimit (0, full.getNumSamples() - 1, (int) std::floor (t * rate) - (int) (rate * 0.001));
    const int len = jlimit (64, full.getNumSamples() - s0, (int) ((jmin (maxLen, jmax (0.05, next - t)) + 0.001) * rate));
    AudioBuffer<float> b (full.getNumChannels(), len);
    for (int c = 0; c < full.getNumChannels(); ++c) b.copyFrom (c, 0, full, c, s0, len);
    // fundido de salida de 8 ms y normalizacion suave (que el canal suene a nivel)
    const int fade = jmin (len / 4, (int) (rate * 0.008));
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < fade; ++i) b.setSample (c, len - 1 - i, b.getSample (c, len - 1 - i) * (float) i / (float) fade);
    const float pk = b.getMagnitude (0, len);
    if (pk > 1.0e-5f) b.applyGain (0.89f / pk);
    return b;
}

int buildChannels (SequencerEngine& engine, CreateView& owner, const std::vector<Part>& parts, const Options& o)
{
    std::vector<const Part*> used, audible;
    for (auto& p : parts)
    {
        if (! p.hits.empty()) used.push_back (&p);
        // para el clon exacto tambien suena el audio de las piezas sin golpes claros (la suma debe ser el original)
        if (! p.hits.empty() || p.rmsDb > -60.0f) audible.push_back (&p);
    }
    if (used.empty() && ! o.fullAudioChannels) return 0;
    if (engine.getNumInstruments() + (int) used.size() + (o.fullAudioChannels ? (int) audible.size() : 0) > SequencerEngine::maxChannels) return -1;
    const double bpm = jlimit (30.0, 300.0, o.bpm > 0 ? o.bpm : 120.0);
    const double secPerTick = 60.0 / (bpm * PPQ);
    double last = 0.0;
    for (auto* p : used) for (auto& h : p->hits) last = jmax (last, h.first);
    const double span = o.lengthSeconds > 0 ? o.lengthSeconds : last - o.startSeconds + 0.5;
    const int bars = jlimit (1, o.maxBars, (int) std::ceil (span / (240.0 / bpm) - 1.0e-6));
    if (o.newPattern)
    {
        const int seqBefore = (int) engine.edit().size();
        owner.newSequence (false);
        if ((int) engine.edit().size() == seqBefore) return 0;
        engine.setTempo (bpm);
        auto& sq = engine.currentSequence();
        sq.bars = bars;
        sq.beatsPerBar = 4;
        sq.name = o.patternName.substring (0, 24);
    }
    std::vector<std::pair<int, const Part*>> chans;
    for (auto* p : used)
    {
        double rate = 44100.0;
        auto shot = oneShot (*p, rate);
        if (shot.getNumSamples() == 0) continue;
        auto sc = std::make_unique<SampleChannel>();
        sc->set ("poly", p->id == "hihat" ? 1.0f : 8.0f);   // charles: el abierto lo corta el cerrado
        sc->set ("sustain", 1.0f);
        sc->set ("release", 60.0f);
        sc->setSample (std::move (shot), rate, p->name + (o.fullAudioChannels ? " (MIDI)" : " (IA)"));
        const int ch = engine.addInstrument (std::move (sc));
        if (o.midiMuted) engine.channelMute[(size_t) ch] = true;
        chans.push_back ({ ch, p });
    }
    if (o.fullAudioChannels)
        for (auto* p : audible)
        {
            AudioBuffer<float> full;
            double rate = 44100.0;
            if (engine.getNumInstruments() >= SequencerEngine::maxChannels || ! xtk::readAudio (p->audio, full, rate)) continue;
            // audio real de la pieza desde el primer tiempo, exactamente los compases del patron
            const int s0 = jlimit (0, full.getNumSamples(), (int) std::llround (o.startSeconds * rate));
            const int len = jmax (1, (int) std::llround (bars * 240.0 / bpm * rate));
            AudioBuffer<float> part (full.getNumChannels(), len);
            part.clear();
            for (int c = 0; c < full.getNumChannels(); ++c) part.copyFrom (c, 0, full, c, s0, jmin (len, full.getNumSamples() - s0));
            auto sc = std::make_unique<SampleChannel>();
            sc->set ("poly", 1.0f);
            sc->set ("sustain", 1.0f);
            sc->setSample (std::move (part), rate, p->name);
            const int ch = engine.addInstrument (std::move (sc));
            chans.push_back ({ -ch - 1, p });   // marca: canal de audio completo
        }
    engine.ensureTracks();
    auto& sq = engine.currentSequence();
    const int64 total = sq.lengthTicks();
    for (auto& [chRaw, p] : chans)
    {
        if (chRaw < 0)
        {
            const int ch = -chRaw - 1;
            if (! isPositiveAndBelow (ch, (int) sq.tracks.size())) continue;
            Note n;
            n.tick = 0; n.length = (int) total; n.note = 60; n.velocity = 100; n.id = engine.nextNoteId();
            sq.tracks[(size_t) ch].notes.push_back (n);
            continue;
        }
        if (! isPositiveAndBelow (chRaw, (int) sq.tracks.size())) continue;
        for (size_t i = 0; i < p->hits.size(); ++i)
        {
            const double t = p->hits[i].first - o.startSeconds;
            const int64 tick = (int64) std::llround (t / secPerTick);
            if (tick < 0 || tick >= total) continue;
            const double next = i + 1 < p->hits.size() ? p->hits[i + 1].first - o.startSeconds : t + 1.0;
            Note n;
            n.tick = tick;
            n.length = (int) jlimit<juce::int64> (6, PPQ, (int64) ((next - t) / secPerTick));
            n.note = 60;
            n.velocity = p->hits[i].second;
            n.id = engine.nextNoteId();
            sq.tracks[(size_t) chRaw].notes.push_back (n);
        }
    }
    for (auto& t : sq.tracks) t.sort();
    engine.commit();
    owner.refreshAll();
    return (int) chans.size();
}

bool writeMidi (const std::vector<Part>& parts, double bpm, double startSeconds, const File& f)
{
    MidiFile mf;
    const int tpq = 960;
    mf.setTicksPerQuarterNote (tpq);
    const double tps = bpm / 60.0 * tpq;
    MidiMessageSequence conductor;
    conductor.addEvent (MidiMessage::tempoMetaEvent ((int) std::round (60000000.0 / bpm)), 0);
    conductor.addEvent (MidiMessage::timeSignatureMetaEvent (4, 4), 0);
    mf.addTrack (conductor);
    for (auto& p : parts)
    {
        if (p.hits.empty()) continue;
        MidiMessageSequence s;
        auto name = MidiMessage::textMetaEvent (3, p.name);
        s.addEvent (name, 0);
        for (auto& h : p.hits)
        {
            const double t = (h.first - startSeconds) * tps;
            if (t < 0) continue;
            s.addEvent (MidiMessage::noteOn (10, p.gmNote, (uint8) h.second), t);
            s.addEvent (MidiMessage::noteOff (10, p.gmNote), t + tpq / 8.0);
        }
        s.updateMatchedPairs();
        mf.addTrack (s);
    }
    f.deleteFile();
    FileOutputStream os (f);
    return os.openedOk() && mf.writeTo (os, 1);
}
}
