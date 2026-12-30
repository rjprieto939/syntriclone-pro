#include "seq/Sequencer.h"
#include "seq/SampleChannel.h"
#include "fx/rtconsole/RtConsole.h"
#include "seq/MusicTools.h"
#include "seq/NativeSynths.h"
#include "seq/NativeSynths2.h"
#include "seq/PluginInstrument.h"

namespace syntri::seq
{
using namespace juce;

SequencerEngine::SequencerEngine()
{
    for (auto& k : knobValues) k = 64;
    for (auto& p : padActivity) p = 0;
    for (int i = 0; i < maxChannels; ++i)
    {
        channelVolume[(size_t) i] = 1.0f; channelPan[(size_t) i] = 0.0f; channelPitch[(size_t) i] = 0; channelPeak[(size_t) i] = 0.0f;
        liveVol[(size_t) i] = 1.0f; livePan[(size_t) i] = 0.0f; autoTouched[(size_t) i] = 0;
        lastChanGain[(size_t) i] = -1.0f;
    }
    chanBuf.setSize (2, 4096);
    auto sampler = std::make_unique<PadSampler>();
    drums = sampler.get();
    channels.push_back (std::move (sampler));
    drums->setEngine (spec);
    drums->loadDefaultKit();

    Sequence s;
    Track t;
    t.name = "Pista 01";
    s.tracks.push_back (t);
    sequences.push_back (s);
    mix.setSize (2, 4096);
    events.reserve (1024);
    arpHeld.reserve (64);
    midiIn.reset (44100.0);
    commit();
    startTimerHz (30);
}

SequencerEngine::~SequencerEngine()
{
    stopTimer();
}

void SequencerEngine::prepare (double rate, int block)
{
    deviceRate = rate;
    maxBlock = jmax (block, 64);
    mix.setSize (2, jmax (4096, maxBlock));
    chanBuf.setSize (2, jmax (4096, maxBlock));
    conIn.setSize (2 * maxChannels, jmax (4096, maxBlock));
    conOut.setSize (2, jmax (4096, maxBlock));
    clock.setSampleRate (rate);
    idleClock.setSampleRate (rate);
    midiIn.reset (rate);
    for (auto& c : channels)
        c->prepare (rate, maxBlock);
    outputStage.prepare (rate, spec);
    lateEvents.reserve (1024);
}

void SequencerEngine::setEngineModel (EngineModel m, bool linear60)
{
    spec = getSpec (m, linear60);
    for (auto& c : channels)
        c->setEngine (spec);
    outputStage.prepare (deviceRate, spec);
    sendChangeMessage();
}

int SequencerEngine::addInstrument (std::unique_ptr<Instrument> inst)
{
    inst->prepare (deviceRate, maxBlock);
    inst->setEngine (spec);
    const ScopedLock sl (channelsLock);
    channels.push_back (std::move (inst));
    return (int) channels.size() - 1;
}

void SequencerEngine::replaceInstrument (int channel, std::unique_ptr<Instrument> inst)
{
    if (channel <= 0 || channel >= (int) channels.size() || inst == nullptr) return; // el canal 0 es siempre el sampler de pads
    inst->prepare (deviceRate, maxBlock);
    inst->setEngine (spec);
    std::unique_ptr<Instrument> old;
    {
        const ScopedLock sl (channelsLock);
        old = std::move (channels[(size_t) channel]);
        channels[(size_t) channel] = std::move (inst);
    }
    if (old != nullptr) old->allNotesOff();
    old.reset(); // fuera del candado
    // la automatizacion de parametros del sinte anterior ya no sirve
    for (auto& sq : sequences)
        sq.automation.erase (std::remove_if (sq.automation.begin(), sq.automation.end(), [channel] (const SeqAutomation& a) {
            return a.channel == channel && (a.param.startsWith ("p:") || a.param.startsWith ("vst:")); }), sq.automation.end());
    song.automation.erase (std::remove_if (song.automation.begin(), song.automation.end(), [channel] (const SeqAutomation& a) {
        return a.channel == channel && (a.param.startsWith ("p:") || a.param.startsWith ("vst:")); }), song.automation.end());
    commit();
}

void SequencerEngine::addDefaultInstruments()
{
    // Instrumentos nativos listos en el Channel Rack de un proyecto nuevo
    auto add = [this] (const String& id, const StringArray& wanted) {
        auto inst = createNativeSynth (id);
        if (inst == nullptr) return;
        const auto presets = inst->getPresets();
        String chosen = presets.empty() ? String() : presets.front().name;
        for (auto& w : wanted)
        {
            bool found = false;
            for (auto& p : presets)
                if (p.name.containsIgnoreCase (w)) { chosen = p.name; found = true; break; }
            if (found) break;
        }
        if (chosen.isNotEmpty()) inst->applyPreset (chosen);
        addInstrument (std::move (inst));
    };
    add ("bass303", { "Acid clasico" });
    add ("fm4", { "Bajo", "DX", "Piano" });
    add ("pluck", { "Pluck clasico" });
    ensureTracks();
    commit();
}

void SequencerEngine::resetInstruments()
{
    std::vector<std::unique_ptr<Instrument>> old;
    {
        const ScopedLock sl (channelsLock);
        while (channels.size() > 1)
        {
            old.push_back (std::move (channels.back()));
            channels.pop_back();
        }
    }
    old.clear(); // se destruyen fuera del candado
    for (int i = 0; i < PadSampler::numPads; ++i)
        drums->setPad (i, Pad { String::charToString ((juce_wchar) ('A' + i / 16)) + String (i % 16 + 1).paddedLeft ('0', 2) });
    drums->loadDefaultKit();
    selectedChannel = 0;
}

Instrument* SequencerEngine::getInstrument (int i) const
{
    return isPositiveAndBelow (i, (int) channels.size()) ? channels[(size_t) i].get() : nullptr;
}

void SequencerEngine::setCurrentSequence (int i)
{
    current = jlimit (0, (int) sequences.size() - 1, i);
    setTempo (sequences[(size_t) current].bpm);
    commit();
}

int64 SequencerEngine::getPlayLength() const
{
    if (songMode.load() && song.lengthTicks() > 0)
        return (int64) song.lengthBars() * ticksPerBar4_4;
    return sequences[(size_t) current].lengthTicks();
}

const GrooveSetting* SequencerEngine::grooveFor (int program, int clipGroove, float clipAmount) const
{
    // el bloque de la Playlist puede imponer su groove (o quitarlo); si no, el del canal
    thread_local GrooveSetting tmp;
    if (clipGroove >= 0 && clipGroove < (int) grooves.size())
    {
        tmp = GrooveSetting { clipGroove, clipAmount, isPositiveAndBelow (program, maxChannels) ? channelGroove[(size_t) program].velAmount : 0.5f };
        return &tmp;
    }
    if (clipGroove == -1) return nullptr;
    if (! isPositiveAndBelow (program, maxChannels)) return nullptr;
    const auto& g = channelGroove[(size_t) program];
    return (g.groove >= 0 && g.groove < (int) grooves.size() && g.amount > 0.0f) ? &g : nullptr;
}

void SequencerEngine::placeNote (PlayIndex& idx, int64 base, const Note& n, int track, int noteId, int program, const GrooveSetting* gs) const
{
    if (n.muted) return;
    int vel = n.velocity;
    double tick = (double) n.tick;
    if (gs != nullptr)
        tick = applyGroove (grooves[(size_t) gs->groove], n.tick, gs->amount, gs->velAmount, vel);
    // resolucion del secuenciador del motor elegido (SP-1200 24 PPQ, M1 48 PPQ...): las notas caen en su rejilla
    if (spec.seqPPQ > 0 && spec.seqPPQ < PPQ)
    {
        const double q = (double) PPQ / spec.seqPPQ;
        tick = std::round (tick / q) * q;
    }
    double abs = (double) base + tick;
    const double len = (double) idx.length;
    if (abs < 0 || abs >= len) abs = idx.loop && ! idx.song ? std::fmod (std::fmod (abs, len) + len, len) : jlimit (0.0, len - 1.0, abs);
    const int64 it = jlimit ((int64) 0, idx.length - 1, (int64) std::floor (abs));
    const float frac = (float) jlimit (0.0, 0.999, abs - (double) it);
    NoteRef r { track, noteId, n.note, vel, jmax (1, n.length), program, n.tune };
    r.frac = frac;
    if (n.length > PPQ && isPositiveAndBelow (program, (int) channels.size()) && dynamic_cast<SampleChannel*> (channels[(size_t) program].get()) != nullptr) idx.audio.push_back ({ it, r });
    idx.byTick[(size_t) it].push_back (r);
}

std::shared_ptr<const SequencerEngine::PlayIndex> SequencerEngine::buildIndex() const
{
    if (songMode.load() && song.lengthTicks() > 0)
    {
        // Modo cancion: se aplanan los bloques de la Playlist (cada patron se repite dentro de su bloque;
        // un bloque puede llevar solo un canal o solo un pad del patron)
        auto idx = std::make_shared<PlayIndex>();
        idx->length = std::max<int64> (ticksPerBar4_4, (int64) song.lengthBars() * ticksPerBar4_4);
        idx->loop = song.loop; idx->song = true; idx->to = idx->length;
        if (song.hasRegion() && song.loopStart < idx->length) { idx->from = song.loopStart; idx->to = std::min<int64> (idx->length, song.loopEnd); }
        idx->beatsPerBar = 4;
        idx->byTick.resize ((size_t) idx->length);
        const auto& cur = sequences[(size_t) current];
        bool anySolo = false;
        for (auto& t : cur.tracks) anySolo = anySolo || t.solo;
        for (size_t ti = 0; ti < jmax (cur.tracks.size(), channels.size()); ++ti)
            idx->trackAudible.push_back (ti >= cur.tracks.size() || (! cur.tracks[ti].mute && (! anySolo || cur.tracks[ti].solo)));
        for (auto& c : song.clips)
        {
            if (! isPositiveAndBelow (c.sequence, (int) sequences.size()) || ! song.audible (c.track))
                continue;
            const auto& sq = sequences[(size_t) c.sequence];
            const int64 plen = std::max<int64> (1, sq.lengthTicks());
            const float trackVol = song.volumeOf (c.track);
            const int64 start = c.start, end = jmin ((int64) c.end(), idx->length);
            const int64 firstRep = start - ((int64) jmax (0, c.offset) % plen);
            // bucle propio de la pista: lo que hay en [la, lb) se repite hasta el final; lo que venga detras no suena
            const auto tl = song.loopOf (c.track);
            const bool looped = tl.active();
            const int64 la = tl.start, lb = tl.end, ll = tl.len();
            // coloca [t, t + n.length) entre 'from' y 'to'; si empezaba antes, un canal de audio entra por la mitad
            auto put = [&] (int64 t, const Note& n, int track, int program, const GrooveSetting* gs, int64 from, int64 to, int64 shift)
            {
                const bool audio = isPositiveAndBelow (program, (int) channels.size()) && dynamic_cast<SampleChannel*> (channels[(size_t) program].get()) != nullptr;
                if (t >= to || (t < from && (! audio || t + n.length <= from))) return;
                Note m = n;
                if (audio || looped) m.length = (int) jmin ((int64) n.length, to - t);
                if (t >= from) { m.tick = n.tick; placeNote (*idx, t - n.tick + shift, m, track, -1, program, gs); return; }
                const int64 at = from + shift;
                if (n.muted || at < 0 || at >= idx->length) return;
                NoteRef r { track, -1, n.note, n.velocity, (int) jmax ((int64) 1, m.length - (from - t)), program, n.tune };
                r.skip = (int) (from - t);
                if (r.length > PPQ) idx->audio.push_back ({ at, r });
                idx->byTick[(size_t) at].push_back (r);
            };
            for (int64 rep = firstRep; rep < end; rep += plen)
            {
                for (size_t ti = 0; ti < sq.tracks.size(); ++ti)
                {
                    const auto& tr = sq.tracks[ti];
                    if (c.channel >= 0 && tr.program != c.channel) continue;
                    const GrooveSetting* gs = grooveFor (tr.program, c.groove, c.grooveAmount);
                    for (auto& n : tr.notes)
                    {
                        if ((c.note >= 0 && n.note != c.note) || n.tick >= plen || trackVol < 0.005f) continue;
                        const int64 t = rep + n.tick;
                        Note scaled = n;
                        if (trackVol < 0.999f || trackVol > 1.001f) scaled.velocity = jlimit (1, 127, roundToInt ((float) n.velocity * trackVol));
                        put (t, scaled, (int) ti, tr.program, gs, start, looped ? jmin (end, lb) : end, 0);
                        if (looped)
                            for (int64 k = ll; la + k < idx->length; k += ll)
                                put (t, scaled, (int) ti, tr.program, gs, jmax (start, la), jmin (end, lb), k);
                    }
                }
                const int64 a0 = jmax (rep, start), a1 = jmin (end, rep + plen);
                addAutos (*idx, sq.automation, c.channel, rep, a0, looped ? jmin (a1, lb) : a1);
                if (looped && ! sq.automation.empty())
                    for (int64 k = ll; la + k < idx->length; k += ll)
                        if (jmax (a0, la) < jmin (a1, lb)) addAutos (*idx, sq.automation, c.channel, rep + k, jmax (a0, la) + k, jmin (a1, lb) + k);
            }
        }
        addAutos (*idx, song.automation, -1, 0, 0, idx->length); // la de la cancion manda (se aplica despues)
        return idx;
    }

    auto idx = std::make_shared<PlayIndex>();
    const auto& s = sequences[(size_t) current];
    idx->length = std::max<int64> (1, s.lengthTicks());
    idx->to = idx->length;
    idx->loop = s.loop;
    idx->beatsPerBar = s.beatsPerBar;
    idx->byTick.resize ((size_t) idx->length);
    bool anySolo = false;
    for (auto& t : s.tracks) anySolo = anySolo || t.solo;
    for (size_t ti = 0; ti < s.tracks.size(); ++ti)
    {
        const auto& t = s.tracks[ti];
        idx->trackAudible.push_back (! t.mute && (! anySolo || t.solo));
        const GrooveSetting* gs = grooveFor (t.program, -2, 1.0f);
        for (auto& n : t.notes)
            if (n.tick >= 0 && n.tick < idx->length)
                placeNote (*idx, 0, n, (int) ti, n.id, t.program, gs);
    }
    addAutos (*idx, s.automation, -1, 0, 0, idx->length);
    return idx;
}

void SequencerEngine::addAutos (PlayIndex& idx, const std::vector<SeqAutomation>& lanes, int channelFilter, int64 offset, int64 regionStart, int64 regionEnd) const
{
    for (auto& a : lanes)
    {
        if (a.points.empty() || ! isPositiveAndBelow (a.channel, (int) channels.size()) || (channelFilter >= 0 && a.channel != channelFilter))
            continue;
        PlayIndex::Auto x;
        x.lane = a;
        x.offset = offset;
        x.regionStart = regionStart;
        x.regionEnd = regionEnd;
        if (a.param == "vol") x.kind = 0;
        else if (a.param == "pan") x.kind = 1;
        else if (a.param.startsWith ("p:"))
        {
            x.kind = 2;
            if (auto* pi = dynamic_cast<ParamInstrument*> (channels[(size_t) a.channel].get()))
                x.index = pi->indexOf (a.param.substring (2));
            if (x.index < 0) continue;
        }
        else if (a.param.startsWith ("vst:"))
        {
            x.kind = 3;
            x.index = a.param.substring (4).getIntValue();
        }
        else if (a.param == "nvar") x.kind = 4;    // fader NOTE VARIATION de la MPC
        else if (a.param.startsWith ("mute:"))     // mute de pad grabado en tiempo real
        {
            x.kind = 5;
            x.index = jlimit (0, 63, a.param.substring (5).getIntValue());
        }
        else continue;
        idx.autos.push_back (std::move (x));
    }
}

int64 SequencerEngine::posAt (int64 tick, const PlayIndex* idx) const
{
    int64 p = tick + posShift;
    if (idx == nullptr || tick < 0 || ! idx->loop || idx->length <= 0) return p;
    if (p < 0) p += idx->to;                       // justo antes del salto (latencia de grabacion)
    return p >= idx->length ? p % idx->length : p;
}

void SequencerEngine::applyAutomation (const PlayIndex& idx, int64 tick)
{
    if (idx.autos.empty())
        return;
    const int64 pos = jmax ((int64) 0, posAt (tick, &idx));
    for (auto& a : idx.autos)
    {
        if (pos < a.regionStart || pos >= a.regionEnd)
            continue;
        const int ch = a.lane.channel;
        if (! isPositiveAndBelow (ch, (int) channels.size()) || ch >= maxChannels)
            continue;
        const auto touchedBits = autoTouched[(size_t) ch].load();
        const float v = a.lane.valueAt (pos - a.offset);
        switch (a.kind)
        {
            case 0: if ((touchedBits & 1) == 0) channelVolume[(size_t) ch] = volFromNorm (v); break;
            case 1: if ((touchedBits & 2) == 0) channelPan[(size_t) ch] = v * 2.0f - 1.0f; break;
            case 2:
                if ((touchedBits & 4) == 0)
                    if (auto* pi = dynamic_cast<ParamInstrument*> (channels[(size_t) ch].get()))
                    {
                        const auto& info = pi->getParamInfo()[(size_t) a.index];
                        pi->set (a.index, info.min + v * (info.max - info.min));
                    }
                break;
            case 3:
                if ((touchedBits & 4) == 0)
                    if (auto* pl = dynamic_cast<PluginInstrument*> (channels[(size_t) ch].get()))
                    {
                        const auto& params = pl->getPlugin().getParameters();
                        if (isPositiveAndBelow (a.index, params.size()) && std::abs (params[a.index]->getValue() - v) > 1.0e-5f)
                            params[a.index]->setValue (v);
                    }
                break;
            case 5:
                if (auto* ps = dynamic_cast<PadSampler*> (channels[(size_t) ch].get()))
                    ps->padMute[(size_t) a.index] = v > 0.5f;
                break;
            case 4:
                if ((touchedBits & 16) == 0)
                {
                    noteVar = jlimit (0.0f, 1.0f, v); // decay/attack/filtro los aplica la vista
                    updateLiveTune();                 // la afinacion se aplica al pad activo en tiempo real
                }
                break;
            default: break;
        }
    }
}

void SequencerEngine::ensureTracks()
{
    for (auto& sq : sequences)
    {
        while (sq.tracks.size() < channels.size())
        {
            Track t;
            t.program = (int) sq.tracks.size();
            t.name = "Pista " + String ((int) sq.tracks.size() + 1).paddedLeft ('0', 2);
            sq.tracks.push_back (t);
        }
        for (size_t i = 0; i < sq.tracks.size(); ++i)
            sq.tracks[i].program = jmin ((int) i, (int) channels.size() - 1);
    }
}

void SequencerEngine::commit()
{
    ensureTracks();
    auto idx = buildIndex();
    const SpinLock::ScopedLockType sl (publishLock);
    published = std::move (idx);
}

void SequencerEngine::setTempo (double bpm)
{
    requestedTempo = jlimit (20.0, 300.0, bpm);
    if (isPositiveAndBelow (current, (int) sequences.size()))
        sequences[(size_t) current].bpm = requestedTempo.load();
}

void SequencerEngine::setControllerMap (const ControllerMap& m)
{
    const SpinLock::ScopedLockType sl (mapLock);
    controllerMap = m;
}

ControllerMap SequencerEngine::getControllerMap() const
{
    const SpinLock::ScopedLockType sl (mapLock);
    return controllerMap;
}

// ============================================================================
void SequencerEngine::start (int64 fromTick, bool record)
{
    mergeRecorded();
    commit();
    startTick = std::max<int64> (0, fromTick);
    recording = record;
    // En modo cancion, REC graba la automatizacion de la cancion (las notas se graban en modo patron)
    stopRequested = false;
    pendingStart = true;
    playing = true;
    sendChangeMessage();
}

void SequencerEngine::stop()
{
    playing = false;
    countingIn = false;
    // notas aun pulsadas al detener la grabacion: se cierran con su duracion hasta ahora
    for (auto& h : heldNotes)
        if (h.active && recordingNotes())
        {
            Note n;
            n.tick = h.pos;
            n.length = (int) std::max<int64> (1, currentTick.load() - h.absTick);
            n.note = h.note;
            n.velocity = h.velocity;
            n.tune = h.tune;
            pushRecord ({ 0, h.track, n });
            h.active = false;
        }
    recording = false;
    for (auto& c : channels)
        c->allNotesOff();
    numOffs = 0;
    mergeRecorded();
    sendChangeMessage();
}

bool SequencerEngine::togglePadMute (int pad)
{
    auto& d = getDrumSampler();
    pad = jlimit (0, 63, pad);
    const bool now = ! d.padMute[(size_t) pad].load();
    const int g = d.noteGroup[(size_t) pad].load();
    for (int p = 0; p < 64; ++p)
        if (p == pad || (g > 0 && d.noteGroup[(size_t) p].load() == g))
            d.padMute[(size_t) p] = now;
    return now;
}

bool SequencerEngine::popMuteEvent (MuteEvent& e)
{
    if (muteFifo.getNumReady() == 0) return false;
    int s1, n1, s2, n2;
    muteFifo.prepareToRead (1, s1, n1, s2, n2);
    if (n1 > 0) e = muteEvents[(size_t) s1];
    muteFifo.finishedRead (n1);
    return n1 > 0;
}

void SequencerEngine::updateLiveTune()
{
    auto& d = getDrumSampler();
    if (noteVarMode.load() == 0)
        d.liveTune[(size_t) jlimit (0, 63, sixteenLevelsPad.load())] = (float) roundToInt ((noteVar.load() - 0.5f) * 24.0f);
}

void SequencerEngine::padInput (int pad, int velocity)
{
    int s1, n1, s2, n2;
    uiFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) uiEvents[(size_t) s1] = { jlimit (0, 63, pad), velocity };
    uiFifo.finishedWrite (n1);
}

void SequencerEngine::keyInput (int note, int velocity)
{
    int s1, n1, s2, n2;
    uiFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) uiEvents[(size_t) s1] = { -(jlimit (0, 127, note) + 1), velocity };
    uiFifo.finishedWrite (n1);
}

void SequencerEngine::pushRecord (const RecEvent& e)
{
    int s1, n1, s2, n2;
    recFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) recEvents[(size_t) s1] = e;
    recFifo.finishedWrite (n1);
}

void SequencerEngine::mergeRecorded()
{
    int s1, n1, s2, n2;
    const int ready = recFifo.getNumReady();
    if (ready == 0)
        return;
    recFifo.prepareToRead (ready, s1, n1, s2, n2);
    auto& seqn = sequences[(size_t) current];
    auto apply = [&] (const RecEvent& e) {
        if (! isPositiveAndBelow (e.track, (int) seqn.tracks.size()))
            return;
        auto& notes = seqn.tracks[(size_t) e.track].notes;
        if (e.type == 0)
        {
            Note n = e.note;
            n.id = ++noteCounter;
            notes.push_back (n);
        }
        else
            notes.erase (std::remove_if (notes.begin(), notes.end(), [&] (const Note& x) { return x.id == e.note.id; }), notes.end());
    };
    for (int i = 0; i < n1; ++i) apply (recEvents[(size_t) (s1 + i)]);
    for (int i = 0; i < n2; ++i) apply (recEvents[(size_t) (s2 + i)]);
    recFifo.finishedRead (n1 + n2);
    for (auto& t : seqn.tracks)
        t.sort();
    commit();
    sendChangeMessage();
}

void SequencerEngine::serviceExternalSync()
{
    if (extClockSeen.load() > 0)
        extClockSeen = extClockSeen.load() - 1;
    if (extSync.load())
    {
        if (extStopReq.exchange (false))
        {
            if (onExternalTransport) onExternalTransport (false, 0);
            else stop();
        }
        if (extStartReq.exchange (false))
        {
            const int64 from = extSppTicks.load() + std::max<int64> (0, extClocks.load() - 1) * (PPQ / 24);
            if (onExternalTransport) onExternalTransport (true, from);
            else start (from, false);
        }
        if (extTempo.load() > 0 && extTempo.load() != lastAppliedExtTempo && extClockSeen.load() > 0)
        {
            lastAppliedExtTempo = extTempo.load();
            setTempo (lastAppliedExtTempo);
            sendChangeMessage();
        }
    }
    else
        extStartReq = extStopReq = false;
}

void SequencerEngine::timerCallback()
{
    mergeRecorded();
    serviceExternalSync();
    if (stopRequested.exchange (false))
        stop();
}

void SequencerEngine::quantizeExisting (int track)
{
    auto& s = sequences[(size_t) current];
    const auto len = s.lengthTicks();
    for (int t = 0; t < (int) s.tracks.size(); ++t)
    {
        if (track >= 0 && t != track)
            continue;
        for (auto& n : s.tracks[(size_t) t].notes)
            n.tick = timingCorrect.apply (n.tick) % std::max<int64> (1, len);
        s.tracks[(size_t) t].sort();
    }
    commit();
    sendChangeMessage();
}

int SequencerEngine::quantizeNotes (int track, const QuantizeOptions& o)
{
    auto& s = sequences[(size_t) current];
    const auto len = std::max<int64> (1, s.lengthTicks());
    TimingCorrect tc;
    tc.division = o.division;
    tc.swing = o.swing;
    tc.strength = 100;
    tc.shiftTicks = 0;
    const int g = divisionTicks (o.division);
    int moved = 0;
    for (int t = 0; t < (int) s.tracks.size(); ++t)
    {
        if (track >= 0 && t != track) continue;
        for (auto& n : s.tracks[(size_t) t].notes)
        {
            if (o.onlyNote >= 0 && n.note != o.onlyNote) continue;
            const int64 end = n.tick + n.length;
            bool changed = false;
            if (o.starts)
            {
                const int64 target = tc.apply (n.tick);
                const int64 dist = target - n.tick;
                // ventana de captura: solo las notas cercanas a la rejilla (deja intactas las "humanas" lejanas)
                if (o.window >= 100 || std::abs (dist) * 200 <= (int64) g * o.window)
                {
                    const int64 nt = n.tick + (dist * jlimit (0, 100, o.strength) + (dist >= 0 ? 50 : -50)) / 100 + o.shiftTicks;
                    if (nt != n.tick) { n.tick = ((nt % len) + len) % len; changed = true; }
                }
            }
            if (o.ends && o.division != Division::off)
            {
                const int64 qe = ((end + g / 2) / g) * g;
                const int64 ne = end + ((qe - end) * jlimit (0, 100, o.strength)) / 100;
                const int nl = (int) std::max<int64> (1, ne - n.tick);
                if (nl != n.length) { n.length = nl; changed = true; }
            }
            if (changed) ++moved;
        }
        s.tracks[(size_t) t].sort();
    }
    commit();
    sendChangeMessage();
    return moved;
}

bool SequencerEngine::exportMidi (const File& f, String& error) const
{
    MidiFile mf;
    mf.setTicksPerQuarterNote (PPQ);
    const auto& s = sequences[(size_t) current];
    MidiMessageSequence meta;
    meta.addEvent (MidiMessage::tempoMetaEvent ((int) (60000000.0 / s.bpm)), 0);
    meta.addEvent (MidiMessage::timeSignatureMetaEvent (s.beatsPerBar, 4), 0);
    mf.addTrack (meta);
    for (size_t ti = 0; ti < s.tracks.size(); ++ti)
    {
        MidiMessageSequence seqm;
        const int ch = s.tracks[ti].program == 0 ? 10 : jlimit (1, 16, s.tracks[ti].program);
        seqm.addEvent (MidiMessage::textMetaEvent (3, s.tracks[ti].name), 0);
        for (auto& n : s.tracks[ti].notes)
        {
            seqm.addEvent (MidiMessage::noteOn (ch, n.note, (uint8) jlimit (1, 127, n.velocity)), (double) n.tick);
            seqm.addEvent (MidiMessage::noteOff (ch, n.note), (double) (n.tick + jmax (1, n.length)));
        }
        seqm.updateMatchedPairs();
        mf.addTrack (seqm);
    }
    FileOutputStream out (f);
    if (! out.openedOk())
    {
        error = "No se puede escribir " + f.getFullPathName();
        return false;
    }
    out.setPosition (0);
    out.truncate();
    if (! mf.writeTo (out, 1))
    {
        error = "Error al escribir el archivo MIDI";
        return false;
    }
    return true;
}

// ============================================================================
// Hilo de audio
// ============================================================================
void SequencerEngine::scheduleOff (int64 tick, int channel, int note)
{
    if (numOffs < (int) offs.size())
        offs[(size_t) numOffs++] = { tick, channel, note };
}

void SequencerEngine::handleNote (bool isPad, int code, int velocity, int offset, int64 blockStart, bool songRunning, int recOffset)
{
    // posicion real de llegada (para grabar): el MIDI llega durante el bloque anterior
    if (recOffset == 0x7fffffff) recOffset = offset;
    velocity = shapeVelocity (velocity, velocityMode.load());   // sensibilidad o FULL LEVEL (suena y se graba asi)
    if (calibrating.load() && velocity > 0 && songRunning)
    {
        // calibracion: distancia del golpe al tiempo (negra) mas cercano, con la compensacion actual
        const double tickF = clock.tickAtSample (blockStart + recOffset - liveRecordCompSamples.load());
        const double beat = (double) PPQ;
        double dev = std::fmod (tickF, beat);
        if (dev > beat * 0.5) dev -= beat;
        const double ms = dev / beat * 60000.0 / jmax (1.0, getTempo());
        const int c = calibCount.load();
        if (c < (int) calibOffsetsMs.size()) { calibOffsetsMs[(size_t) c] = (float) ms; calibCount = c + 1; }
    }
    midiActivity = midiActivity.load() + 1;
    int channel = isPad ? programForPads() : jlimit (0, (int) channels.size() - 1, selectedChannel.load());
    int note = isPad ? PadSampler::baseNote + code : code;
    // pads dirigidos a una caja de ritmos del rack: cada pad toca su sonido (bombo, caja, charles...)
    if (isPad && channel > 0 && dynamic_cast<DrumMachine*> (channels[(size_t) channel].get()) != nullptr)
        note = code % 16;
    int tune = 0;
    const int slot = isPad ? code : 64 + code;

    if (isPad)
    {
        // 16 Levels: los 16 pads tocan el pad elegido con 16 velocidades o 16 afinaciones
        const int mode = sixteenLevels.load();
        if (mode != 0)
        {
            const int level = code % 16;
            note = PadSampler::baseNote + sixteenLevelsPad.load();
            if (mode == (int) SixteenLevels::velocity && velocity > 0)
                velocity = jlimit (1, 127, (level + 1) * 8 - 1);
            else
                tune = levelTune (mode, level);
        }
        heldPadVel[(size_t) code] = velocity;   // la afinacion del fader NOTE VARIATION la aplica el pad (liveTune)
        if (padMuteMode.load())
        {
            // PAD MUTE: el golpe mutea / desmutea el pad (y su grupo) y se graba en la secuencia
            if (velocity > 0)
            {
                const bool m = togglePadMute (code);
                padActivity[(size_t) code] = velocity;
                if (recordingNotes() && songRunning && ! countingIn.load())
                {
                    const auto idx = audioIndex;
                    const int64 tick = jmax ((int64) 0, clock.tickAtSample (blockStart + recOffset - liveRecordCompSamples.load()));
                    const auto pos = posAt (tick, idx.get());
                    auto& dd = getDrumSampler();
                    const int g = dd.noteGroup[(size_t) code].load();
                    for (int p = 0; p < 64; ++p)
                        if (p == code || (g > 0 && dd.noteGroup[(size_t) p].load() == g))
                        {
                            int s1, n1, s2, n2;
                            muteFifo.prepareToWrite (1, s1, n1, s2, n2);
                            if (n1 > 0) muteEvents[(size_t) s1] = { p, m, pos };
                            muteFifo.finishedWrite (n1);
                        }
                }
            }
            return;
        }
        if (velocity > 0)
        {
            padActivity[(size_t) code] = velocity;
            padHits[(size_t) (code & 63)] = padHits[(size_t) (code & 63)].load() + 1;
            liveHitPad = channel == 0 ? (int) ((note - PadSampler::baseNote) & 63) : -1;   // canal 0 = pads de la MPC (sampler de pads)
            liveHitChannel = channel;
            liveHitCount = liveHitCount.load() + 1;
        }
    }

    if (! isPad)
    {
        if (scaleLock.load())
            note = snapToScale (note, scaleRoot.load(), scaleIndex.load());
        if (arpOn.load())
        {
            // El arpegiador recoge las teclas; las notas salen en la rejilla
            if (velocity > 0)
            {
                if (arpLatch.load() && arpPressed == 0)
                    arpHeld.clear();
                ++arpPressed;
                if (std::find (arpHeld.begin(), arpHeld.end(), note) == arpHeld.end() && arpHeld.size() < 32)
                    arpHeld.push_back (note);
                arpVelocity = velocity;
            }
            else
            {
                arpPressed = jmax (0, arpPressed - 1);
                if (! arpLatch.load())
                    arpHeld.erase (std::remove (arpHeld.begin(), arpHeld.end(), note), arpHeld.end());
            }
            if (arpHeld.empty()) arpCounter = 0;
            return;
        }
    }

    if (! isPad && velocity > 0) { liveHitPad = -1; liveHitChannel = channel; liveHitCount = liveHitCount.load() + 1; }
    const bool repeating = noteRepeat.load() && isPad;
    if (velocity > 0)
    {
        if (! repeating)
            events.push_back ({ offset, evOn, channel, note, velocity, tune });
        if (recordingNotes() && songRunning && ! countingIn.load() && ! repeating)
        {
            const auto idx = audioIndex;
            const int64 tick = jmax ((int64) 0, clock.tickAtSample (blockStart + recOffset - liveRecordCompSamples.load()));
            // Timing Correct en la entrada (como la MPC al grabar)
            int64 q = timingCorrect.apply (tick);
            if (spec.seqPPQ > 0 && spec.seqPPQ < PPQ) // resolucion de grabacion del motor
            {
                const int64 step = PPQ / spec.seqPPQ;
                q = ((q + step / 2) / step) * step;
            }
            auto& h = heldNotes[(size_t) slot];
            h.track = channel;
            h.active = true;
            h.absTick = q;
            h.pos = posAt (q, idx.get());
            h.velocity = velocity;
            h.tune = tune;
            h.note = note;
        }
    }
    else
    {
        events.push_back ({ offset, evOff, channel, note, 0, 0 });
        auto& h = heldNotes[(size_t) slot];
        if (h.active)
        {
            const int64 tickOff = clock.tickAtSample (blockStart + recOffset - liveRecordCompSamples.load());
            Note n;
            n.tick = h.pos;
            n.length = (int) std::max<int64> (1, tickOff - h.absTick);
            n.note = h.note;
            n.velocity = h.velocity;
            n.tune = h.tune;
            pushRecord ({ 0, h.track, n });
            h.active = false;
        }
    }
}

void SequencerEngine::previewAudio (std::shared_ptr<const AudioBuffer<float>> data, double rate)
{
    const SpinLock::ScopedLockType sl (previewLock);
    previewData = std::move (data);
    previewRate = rate;
    previewNew = true;
}

void SequencerEngine::gatherInput (int n, int64 blockStart, bool songRunning)
{
    // Pads/teclas en pantalla
    {
        int s1, n1, s2, n2;
        const int ready = uiFifo.getNumReady();
        uiFifo.prepareToRead (ready, s1, n1, s2, n2);
        auto take = [&] (int i) {
            const auto [code, vel] = uiEvents[(size_t) i];
            if (code >= 0) handleNote (true, code, vel, 0, blockStart, songRunning);
            else           handleNote (false, -code - 1, vel, 0, blockStart, songRunning);
        };
        for (int i = 0; i < n1; ++i) take (s1 + i);
        for (int i = 0; i < n2; ++i) take (s2 + i);
        uiFifo.finishedRead (n1 + n2);
    }
    // MIDI USB (con su desplazamiento dentro del bloque)
    midiBlock.clear();
    midiIn.removeNextBlockOfMessages (midiBlock, n);
    {
        const SpinLock::ScopedTryLockType sl (mapLock);
        if (sl.isLocked())
            audioMap = controllerMap;
    }
    for (const auto meta : midiBlock)
    {
        const auto m = meta.getMessage();
        if (const auto* raw = m.getRawData(); m.getRawDataSize() > 0 && (raw[0] >= 0xF8 || raw[0] == 0xF2))
        {
            handleRealtime (raw, m.getRawDataSize(), jlimit (0, n - 1, meta.samplePosition));
            continue;
        }
        if (learning.load())
        {
            if ((m.isNoteOn() && m.getVelocity() > 0) || m.isController() || m.isPitchWheel())
            {
                const auto* r = m.getRawData();
                learnedMsg = (uint32) r[0] | ((uint32) r[1] << 8) | ((uint32) (m.getRawDataSize() > 2 ? r[2] : 0) << 16);
                learnCount = learnCount.load() + 1;
            }
            continue;
        }
        const auto e = audioMap.map (m, padBank.load());
        // tocar en vivo: el colector reparte los mensajes por el bloque siguiente (un bloque de retardo);
        // en modo de baja latencia suenan al principio del bloque
        const int off = liveLowLatency.load() ? 0 : jlimit (0, n - 1, meta.samplePosition);
        const int arrival = jlimit (0, n - 1, meta.samplePosition) - n;   // momento real en que llego (bloque anterior)
        if (e.type == MappedEvent::pad)
            handleNote (true, e.index, e.value, off, blockStart, songRunning, arrival);
        else if (e.type == MappedEvent::key)
        {
            // si el canal seleccionado es el sampler de pads, el teclado toca los pads (C1 = A01)
            if (selectedChannel.load() == 0 && e.index >= PadSampler::baseNote && e.index < PadSampler::baseNote + 64)
                handleNote (true, e.index - PadSampler::baseNote, e.value, off, blockStart, songRunning, arrival);
            else
            {
                // Octava del teclado: la nota soltada usa la misma octava con la que se pulso
                int shift;
                if (e.value > 0) { shift = jlimit (-4, 4, keyOctave.load()) * 12; keyShiftHeld[(size_t) e.index] = (int8) (shift / 12); }
                else shift = keyShiftHeld[(size_t) e.index] * 12;
                const int nn = e.index + shift;
                if (isPositiveAndBelow (nn, 128))
                {
                    if (e.value == 0 && sustainDown)
                        sustainedKeys[(size_t) nn] = true;       // el pedal mantiene la nota
                    else
                    {
                        if (e.value > 0) sustainedKeys[(size_t) nn] = false;
                        handleNote (false, nn, e.value, off, blockStart, songRunning, arrival);
                    }
                }
            }
        }
        else if (e.type == MappedEvent::transport)
        {
            auto& c = transportPresses[(size_t) jlimit (0, 4, e.index)];
            c = c.load() + 1;
            midiActivity = midiActivity.load() + 1;
        }
        else if (e.type == MappedEvent::program)
        {
            lastProgram = e.index;
            programChanges = programChanges.load() + 1;
            midiActivity = midiActivity.load() + 1;
        }
        else if (e.type == MappedEvent::knob)
        {
            knobValues[(size_t) e.index] = e.value;
            knobChanges = knobChanges.load() + 1;
        }
        else if (e.type == MappedEvent::bend || e.type == MappedEvent::cc)
        {
            midiActivity = midiActivity.load() + 1;
            if (e.type == MappedEvent::cc && e.index == 64)
            {
                sustainDown = e.value >= 64;
                if (! sustainDown)
                    for (int k = 0; k < 128; ++k)
                        if (sustainedKeys[(size_t) k])
                        {
                            sustainedKeys[(size_t) k] = false;
                            handleNote (false, k, 0, off, blockStart, songRunning);
                        }
                continue;
            }
            const int chn = jlimit (0, (int) channels.size() - 1, selectedChannel.load());
            if (auto* inst = channels.empty() ? nullptr : channels[(size_t) chn].get())
            {
                if (e.type == MappedEvent::bend) inst->pitchBend ((float) (e.value - 8192) / 8192.0f * (float) bendRange.load());
                else inst->controller (e.index, e.value);
            }
        }
    }
    extSamplePos += n;
}

void SequencerEngine::handleRealtime (const uint8* raw, int size, int offset)
{
    const uint8 st = raw[0];
    if (st == 0xF8)
    {
        const int64 pos = extSamplePos + offset;
        extClockSeen = 48; // ~1.5 s a 30 Hz sin pulsos => se considera ausente
        if (extLastClock >= 0)
        {
            const double iv = (double) (pos - extLastClock);
            const double minIv = deviceRate * 60.0 / (300.0 * 24.0), maxIv = deviceRate * 60.0 / (20.0 * 24.0);
            if (iv >= minIv * 0.9 && iv <= maxIv * 1.1)
            {
                extIntervals[(size_t) extIntervalWrite] = iv;
                extIntervalWrite = (extIntervalWrite + 1) % (int) extIntervals.size();
                extNumIntervals = jmin (extNumIntervals + 1, (int) extIntervals.size());
                if (extNumIntervals >= 6)
                {
                    double sum = 0;
                    for (int i = 0; i < extNumIntervals; ++i)
                        sum += extIntervals[(size_t) i];
                    const double bpm = jlimit (20.0, 300.0, 60.0 * deviceRate / ((sum / extNumIntervals) * 24.0));
                    extTempo = std::round (bpm * 100.0) / 100.0;
                    if (extSync.load() && std::abs (extTempo.load() - requestedTempo.load()) > 0.05)
                        requestedTempo = extTempo.load();
                }
            }
            else
                extNumIntervals = 0; // hueco o salto: se vuelve a medir
        }
        extLastClock = pos;
        if (extRunning.load())
            extClocks = extClocks.load() + 1;
    }
    else if (st == 0xFA || st == 0xFB) // Start / Continue
    {
        if (st == 0xFA)
            extSppTicks = 0;
        extClocks = 0;
        extRunning = true;
        if (extSync.load())
            extStartReq = true;
        else // sin seguir el reloj: el Start del controlador funciona como su boton PLAY
            transportPresses[tPlay] = transportPresses[tPlay].load() + 1;
    }
    else if (st == 0xFC) // Stop
    {
        extRunning = false;
        if (extSync.load())
            extStopReq = true;
        else
            transportPresses[tStop] = transportPresses[tStop].load() + 1;
    }
    else if (st == 0xF2 && size >= 3) // Song Position Pointer (semicorcheas)
    {
        extSppTicks = (int64) ((raw[1] & 0x7F) | ((raw[2] & 0x7F) << 7)) * (PPQ / 4);
        extClocks = 0;
    }
}

void SequencerEngine::renderBlock (AudioBuffer<float>& dest, int n, int64)
{
    if (pendingStart.exchange (false))
    {
        const auto sb = std::max<int64> (0, (int64) countInBars.load()) * (recordingNotes() ? 4 * PPQ : 0);
        clock.reset (startTick.load() - sb);
        countingIn = sb > 0;
        numOffs = 0;
        posShift = 0;
        enterAt = true;
        currentPos = startTick.load();
        lateEvents.clear();
    }
    else if (extSync.load() && extRunning.load() && playing.load() && ! countingIn.load())
    {
        // Bloqueo de fase con el reloj externo: si la deriva supera 1/8 de negra se recoloca
        const int64 expected = extSppTicks.load() + std::max<int64> (0, extClocks.load() - 1) * (PPQ / 24);
        const int64 now = clock.tickAtSample (clock.now());
        if (std::abs (now - expected) > PPQ / 8)
        {
            clock.reset (expected); // las notas pendientes de apagar se cierran en cuanto pasa su tick
        }
    }
    process (dest, n, playing.load());
}

void SequencerEngine::renderIdle (AudioBuffer<float>& dest, int n)
{
    process (dest, n, false);
}

void SequencerEngine::processEq (int ch, AudioBuffer<float>& b, int start, int n)
{
    auto& st = eqState[(size_t) ch];
    const auto& eq = channelEq[(size_t) ch];
    const float lo = eq.lowDb.load(), mi = eq.midDb.load(), hz = eq.midHz.load(), hi = eq.highDb.load();
    if (lo != st.lastLow || mi != st.lastMid || hz != st.lastHz || hi != st.lastHigh)
    {
        // coeficientes RBJ: estante grave, campana de medios (Q 0,9) y estante agudo
        auto set = [this] (Biquad& q, int type, double f, double gainDb) {
            const double A = std::pow (10.0, gainDb / 40.0), w = MathConstants<double>::twoPi * jlimit (20.0, deviceRate * 0.45, f) / deviceRate;
            const double cw = std::cos (w), sw = std::sin (w);
            double b0, b1, b2, a0, a1, a2;
            if (type == 1)
            {
                const double alpha = sw / (2.0 * 0.9);
                b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A; a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A;
            }
            else
            {
                const double alpha = sw / 2.0 * std::sqrt (2.0), sA = 2.0 * std::sqrt (A) * alpha;
                if (type == 0)
                {
                    b0 = A * ((A + 1) - (A - 1) * cw + sA); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - sA);
                    a0 = (A + 1) + (A - 1) * cw + sA; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - sA;
                }
                else
                {
                    b0 = A * ((A + 1) + (A - 1) * cw + sA); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - sA);
                    a0 = (A + 1) - (A - 1) * cw + sA; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - sA;
                }
            }
            q.b0 = (float) (b0 / a0); q.b1 = (float) (b1 / a0); q.b2 = (float) (b2 / a0); q.a1 = (float) (a1 / a0); q.a2 = (float) (a2 / a0);
        };
        set (st.band[0], 0, 100.0, lo);
        set (st.band[1], 1, hz, mi);
        set (st.band[2], 2, 8000.0, hi);
        st.lastLow = lo; st.lastMid = mi; st.lastHz = hz; st.lastHigh = hi;
    }
    for (int c = 0; c < jmin (2, b.getNumChannels()); ++c)
    {
        float* d = b.getWritePointer (c, start);
        for (auto& q : st.band)
            for (int i = 0; i < n; ++i)
            {
                // forma directa II transpuesta
                const float x = d[i];
                const float y = q.b0 * x + q.z1[c];
                q.z1[c] = q.b1 * x - q.a1 * y + q.z2[c];
                q.z2[c] = q.b2 * x - q.a2 * y;
                d[i] = y;
            }
    }
}

void SequencerEngine::process (AudioBuffer<float>& dest, int n, bool songRunning)
{
    dest.clear (0, n);
    const ScopedTryLock channelGuard (channelsLock);
    if (! channelGuard.isLocked())
    {
        (songRunning ? clock : idleClock).advance (n);
        return;
    }
    const auto procStart = Time::getHighResolutionTicks();
    chanTicks.fill (0);
    if (mix.getNumSamples() < n)
        mix.setSize (2, n, false, false, true);
    mix.clear();
    events.clear();

    // Tempo (se aplica en el hilo de audio para que el cambio sea continuo)
    if (requestedTempo.load() != audioTempo)
    {
        audioTempo = requestedTempo.load();
        clock.setTempo (audioTempo);
        idleClock.setTempo (audioTempo);
    }
    {
        const SpinLock::ScopedTryLockType sl (publishLock);
        if (sl.isLocked() && published != audioIndex)
            audioIndex = published;
    }

    Clock& clk = songRunning ? clock : idleClock;
    const int64 s0 = clk.now();
    gatherInput (n, s0, songRunning);

    // Rango de ticks cuyo instante cae en esta tanda de muestras
    // Ticks de este bloque: el reloj continua exactamente donde quedo (ni saltos ni repeticiones)
    int64 t0 = 0, t1 = -1;
    clk.blockTicks (s0, n, t0, t1);
    auto offsetOf = [&] (int64 t) { return (int) jlimit<int64> (0, n - 1, clk.sampleOfTick (t) - s0); };

    const auto idx = audioIndex;
    if (songRunning && idx != nullptr && t0 >= 0)
        applyAutomation (*idx, t0);
    // MIDI Clock de salida (24 pulsos por negra = cada 4 ticks de 96 PPQ)
    auto* clockOut = clockOutput.load();
    clockBuf.clear();
    if (clockOut != nullptr)
    {
        if (songRunning && ! clockRunning && t0 >= 0)
        {
            const int beats16 = (int) (jmax ((int64) 0, t0) / (PPQ / 4));          // posicion en semicorcheas (SPP)
            clockBuf.addEvent (MidiMessage::songPositionPointer (beats16), 0);
            clockBuf.addEvent (MidiMessage::midiStart(), 0);
            clockRunning = true;
        }
        else if (! songRunning && clockRunning)
        {
            clockBuf.addEvent (MidiMessage::midiStop(), 0);
            clockRunning = false;
        }
        if (songRunning)
            for (int64 t = jmax ((int64) 0, t0); t <= t1; ++t)
                if (t % (PPQ / 24) == 0)
                    clockBuf.addEvent (MidiMessage::midiClock(), offsetOf (t));
        if (! clockBuf.isEmpty())
            clockOut->sendBlockOfMessages (clockBuf, Time::getMillisecondCounterHiRes() + clockLatencyMs.load(), deviceRate);
    }
    else
        clockRunning = false;
    // notas con groove que cayeron en este bloque
    if (! lateEvents.empty())
    {
        if (! songRunning) lateEvents.clear();
        else
        {
            size_t keep = 0;
            for (auto& le : lateEvents)
            {
                if (le.first < s0 + n)
                {
                    auto ev = le.second;
                    ev.offset = (int) jlimit<int64> (0, n - 1, le.first - s0);
                    events.push_back (ev);
                }
                else lateEvents[keep++] = le;
            }
            lateEvents.resize (keep);
        }
    }
    const double spt = clk.samplesPerTick();
    for (int64 t = t0; t <= t1; ++t)
    {
        const int off = offsetOf (t);

        // Posicion: al llegar al final del bucle se vuelve a su principio
        const int passes = renderPasses.load();
        if (songRunning && idx != nullptr && t >= 0 && idx->loop && passes == 0)
        {
            const int64 p = t + posShift;
            if (p == idx->to || p >= idx->length)
            {
                const int64 zone = jmax ((int64) 1, idx->to - idx->from);
                posShift = idx->from + (idx->to == idx->length ? (p - idx->to) % zone : 0) - t;
                enterAt = true;
                if (idx->song) for (int i = 0; i < numOffs; ++i) offs[(size_t) i].tick = jmin (offs[(size_t) i].tick, t);   // lo que cruza el final del bucle se corta ahi
            }
        }

        // Los finales de nota van ANTES que los principios: una nota que dura todo el patron se vuelve a tocar en cada vuelta
        for (int i = 0; i < numOffs;)
        {
            if (offs[(size_t) i].tick <= t)
            {
                events.push_back ({ off, evOff, offs[(size_t) i].channel, offs[(size_t) i].note, 0, 0 });
                offs[(size_t) i] = offs[(size_t) --numOffs];
            }
            else
                ++i;
        }

        if (songRunning && idx != nullptr)
        {
            if (t >= 0 && countingIn.load())
                countingIn = false;

            // Metronomo (cuenta previa y grabacion)
            if (((metronome.load() && (! metronomeRecordOnly.load() || recording.load())) || t < 0) && ((t % PPQ) + PPQ) % PPQ == 0)
                events.push_back ({ off, evClick, 0, ((((t < 0 ? t : t + posShift) % ((int64) idx->beatsPerBar * PPQ)) + (int64) idx->beatsPerBar * PPQ) % ((int64) idx->beatsPerBar * PPQ)) == 0 ? 1 : 0, 0, 0 });

            if (t >= 0)
            {
                const int64 pos = passes > 0 ? (t < idx->length * passes ? t % idx->length : -1) : t + posShift;
                if (pos < 0 || pos >= idx->length)
                {
                    stopRequested = true;
                    break;
                }
                currentTick = t;
                currentPos = pos;
                if (enterAt)
                {
                    // al entrar a mitad de una nota larga de audio, suena desde ese punto
                    enterAt = false;
                    if (pos > 0)
                        for (auto& [at, r] : idx->audio)
                            if (at < pos && at + r.length > pos && isPositiveAndBelow (r.track, (int) idx->trackAudible.size()) && idx->trackAudible[(size_t) r.track])
                            {
                                const int ch = jlimit (0, (int) channels.size() - 1, r.program);
                                events.push_back ({ off, evOn, ch, r.note, r.velocity, r.tune, (double) (pos - at + r.skip) * 60.0 / (jmax (1.0, audioTempo) * PPQ) });
                                scheduleOff (t + at + r.length - pos, ch, r.note);
                            }
                }
                for (auto& r : idx->byTick[(size_t) pos])
                {
                    if (! isPositiveAndBelow (r.track, (int) idx->trackAudible.size()) || ! idx->trackAudible[(size_t) r.track])
                        continue;
                    // ERASE: mantener borrar + pad elimina ese pad al pasar el cabezal
                    if (erase.load() && r.noteId >= 0 && r.note >= PadSampler::baseNote && r.note < PadSampler::baseNote + 64
                        && heldPadVel[(size_t) (r.note - PadSampler::baseNote)] > 0)
                    {
                        Note del;
                        del.id = r.noteId;
                        pushRecord ({ 1, r.track, del });
                        continue;
                    }
                    const int ch = jlimit (0, (int) channels.size() - 1, r.program);
                    if (r.frac > 0.0f)
                    {
                        // posicion fina (groove): puede caer en el bloque siguiente
                        const int64 at = clk.sampleOfTick (t) + (int64) std::llround (r.frac * spt);
                        if (at - s0 < n) events.push_back ({ (int) std::max<int64> (0, at - s0), evOn, ch, r.note, r.velocity, r.tune });
                        else if (lateEvents.size() < lateEvents.capacity()) lateEvents.push_back ({ at, Event { 0, evOn, ch, r.note, r.velocity, r.tune } });
                    }
                    else
                        events.push_back ({ off, evOn, ch, r.note, r.velocity, r.tune, (double) r.skip * 60.0 / (jmax (1.0, audioTempo) * PPQ) });
                    scheduleOff (t + r.length, ch, r.note);
                    if (r.note >= PadSampler::baseNote && r.note < PadSampler::baseNote + 64)
                        padActivity[(size_t) (r.note - PadSampler::baseNote)] = r.velocity;
                }
            }
        }

        // Note Repeat: dispara los pads mantenidos en cada punto de la rejilla (con swing)
        if (noteRepeat.load())
        {
            const Division d = repeatFollowsTC.load() ? (timingCorrect.division == Division::off ? Division::q16 : timingCorrect.division)
                                                      : (Division) repeatDivision.load();
            const int g = divisionTicks (d);
            TimingCorrect tc = timingCorrect;
            tc.division = d;
            const int sw = tc.swingOffsetTicks();
            const int64 tt = t < 0 ? 0 : t;
            const int64 k = tt / g;
            bool hit = false;
            for (int64 kk : { k, k - 1 })
                if (kk >= 0 && kk * g + ((kk & 1) ? sw : 0) == tt)
                    hit = true;
            if (hit && t >= 0)
            {
                for (int p = 0; p < 64; ++p)
                {
                    const int vel = heldPadVel[(size_t) p];
                    if (vel <= 0)
                        continue;
                    int note = PadSampler::baseNote + p, tune = 0;
                    const int mode = sixteenLevels.load();
                    int v = vel;
                    if (mode != 0)
                    {
                        note = PadSampler::baseNote + sixteenLevelsPad.load();
                        if (mode == (int) SixteenLevels::velocity) v = jlimit (1, 127, (p % 16 + 1) * 8 - 1);
                        else tune = levelTune (mode, p % 16);
                    }
                    events.push_back ({ off, evOn, programForPads(), note, v, tune });
                    scheduleOff (t + jmax (1, g / 2), programForPads(), note);
                    padActivity[(size_t) p] = v;
                    if (songRunning && recordingNotes() && ! countingIn.load() && idx != nullptr)
                    {
                        Note rn;
                        rn.tick = posAt (t, idx.get());
                        rn.length = jmax (1, g / 2);
                        rn.note = note;
                        rn.velocity = v;
                        rn.tune = tune;
                        pushRecord ({ 0, programForPads(), rn });
                    }
                }
            }
        }

        // Arpegiador sincronizado a la rejilla
        if (arpOn.load() && ! arpHeld.empty() && t >= 0)
        {
            const Division d = (Division) arpDivision.load();
            const int g = divisionTicks (d);
            TimingCorrect tc = timingCorrect;
            tc.division = d;
            const int sw = tc.swingOffsetTicks();
            const int64 k = t / g;
            bool hit = false;
            for (int64 kk : { k, k - 1 })
                if (kk >= 0 && kk * g + ((kk & 1) ? sw : 0) == t)
                    hit = true;
            if (hit)
            {
                const int ch = jlimit (0, (int) channels.size() - 1, selectedChannel.load());
                const int len = jmax (1, g * jlimit (5, 100, arpGate.load()) / 100);
                for (int nn : arpStep (arpHeld, (ArpMode) arpMode.load(), arpOctaves.load(), arpCounter, arpRng))
                {
                    if (nn > 127) continue;
                    events.push_back ({ off, evOn, ch, nn, arpVelocity, 0 });
                    scheduleOff (t + len, ch, nn);
                    if (songRunning && recordingNotes() && ! countingIn.load() && idx != nullptr)
                    {
                        Note rn;
                        rn.tick = posAt (t, idx.get());
                        rn.length = len;
                        rn.note = nn;
                        rn.velocity = arpVelocity;
                        pushRecord ({ 0, ch, rn });
                    }
                }
                ++arpCounter;
            }
        }
    }

    // Ejecutar eventos en su muestra exacta, renderizando los instrumentos por tramos
    std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.offset < b.offset; });
    int pos = 0;
    const bool soloActive = anySolo();
    // con la consola RETRACKER cada canal entra en su tira (la consola pone volumen, paneo, mute y solo)
    const SpinLock::ScopedTryLockType conGuard (consoleLock);
    rtc::Console* con = conGuard.isLocked() ? rackConsole.load() : nullptr;
    if (con != nullptr && con->getNumChannels() <= 0) con = nullptr;
    if (con != nullptr) conActive.fill (false);
    {
        const double bpmNow = getTempo();
        const bool runningNow = playing.load() && ! countingIn.load();
        const double beatNow = (double) jmax ((int64) 0, currentTick.load()) / (double) PPQ;
        for (auto& c : channels) { c->setTempo (bpmNow); c->setTransport (runningNow, beatNow); }
    }
    auto renderTo = [&] (int upTo) {
        if (upTo <= pos) return;
        const int len = upTo - pos;
        if (chanBuf.getNumSamples() < upTo)
            chanBuf.setSize (2, jmax (upTo, maxBlock), false, false, true);
        for (size_t ci = 0; ci < channels.size(); ++ci)
        {
            const int cidx = (int) jmin (ci, (size_t) maxChannels - 1);
            const bool silenced = channelMute[(size_t) cidx].load() || (soloActive && ! channelSolo[(size_t) cidx].load());
            const float vol = silenced ? 0.0f : channelVolume[(size_t) cidx].load(), pn = channelPan[(size_t) cidx].load();
            auto* fx = channelFx[(size_t) cidx].load();
            const bool hasFx = fx != nullptr && ! fx->isEmpty();
            // canal en silencio: no se procesa (ahorro de CPU); se despierta con la primera nota.
            // Con efectos (reverb, delay...) se sigue procesando para no cortar las colas.
            if (! hasFx && ! chanAwake[(size_t) cidx] && channels[ci]->isIdle())
            {
                lastChanGain[(size_t) cidx] = vol;
                continue;
            }
            const auto t0 = Time::getHighResolutionTicks();
            chanBuf.clear (0, pos, len);
            chanBuf.clear (1, pos, len);
            channels[ci]->render (chanBuf, pos, len);
            chanAwake[(size_t) cidx] = ! channels[ci]->isIdle();
            chanTicks[(size_t) cidx] += Time::getHighResolutionTicks() - t0;
            if (! channelEq[(size_t) cidx].isFlat()) processEq (cidx, chanBuf, pos, len);
            if (hasFx)
            {
                AudioBuffer<float> view (chanBuf.getArrayOfWritePointers(), 2, pos, len);
                fx->process (view, len);
            }
            if (con != nullptr && cidx < con->getNumChannels())
            {
                if (! conActive[(size_t) cidx])
                {
                    conActive[(size_t) cidx] = true;
                    if (pos > 0) { conIn.clear (2 * cidx, 0, pos); conIn.clear (2 * cidx + 1, 0, pos); }
                }
                conIn.copyFrom (2 * cidx, pos, chanBuf, 0, pos, len);
                conIn.copyFrom (2 * cidx + 1, pos, chanBuf, 1, pos, len);
                const float pk = jmax (chanBuf.getMagnitude (0, pos, len), chanBuf.getMagnitude (1, pos, len));
                if (pk > channelPeak[(size_t) cidx].load()) channelPeak[(size_t) cidx] = pk;
            if (pk > channelPeakRack[(size_t) cidx].load()) channelPeakRack[(size_t) cidx] = pk;
                if (pk > channelPeakRack[(size_t) cidx].load()) channelPeakRack[(size_t) cidx] = pk;
                continue;
            }
            const float g0 = lastChanGain[(size_t) cidx] < 0.0f ? vol : lastChanGain[(size_t) cidx];
            lastChanGain[(size_t) cidx] = vol;
            const float pl = jmin (1.0f, 1.0f - pn), pr = jmin (1.0f, 1.0f + pn);
            mix.addFromWithRamp (0, pos, chanBuf.getReadPointer (0, pos), len, g0 * pl, vol * pl);
            mix.addFromWithRamp (1, pos, chanBuf.getReadPointer (1, pos), len, g0 * pr, vol * pr);
            const float pk = jmax (chanBuf.getMagnitude (0, pos, len), chanBuf.getMagnitude (1, pos, len)) * vol;
            if (pk > channelPeak[(size_t) cidx].load()) channelPeak[(size_t) cidx] = pk;
            liveVol[(size_t) cidx] = vol;
            livePan[(size_t) cidx] = pn;
        }
        // metronomo
        if (clickEnv > 1.0e-4f)
            for (int i = pos; i < upTo; ++i)
            {
                clickPhase += clickFreq / (float) deviceRate;
                const float s = std::sin (MathConstants<float>::twoPi * clickPhase) * clickEnv * metronomeLevel.load();
                clickEnv *= 0.9985f;
                mix.addSample (0, i, s);
                mix.addSample (1, i, s);
            }
        pos = upTo;
    };
    for (auto& e : events)
    {
        renderTo (e.offset);
        if (e.type == evClick)
        {
            clickFreq = e.note == 1 ? 2000.0f : 1000.0f;
            clickEnv = 1.0f;
            clickPhase = 0.0f;
        }
        else if (auto* inst = channels[(size_t) jlimit (0, (int) channels.size() - 1, e.channel)].get())
        {
            if (e.type == evOn && ((renderOnlyChannel.load() >= 0 && e.channel != renderOnlyChannel.load())
                                   || (renderOnlyNote.load() >= 0 && e.note != renderOnlyNote.load())))
                continue;
            if (e.type == evOn)
            {
                const int tn = e.tune + channelPitch[(size_t) jlimit (0, maxChannels - 1, e.channel)].load();
                if (e.skip > 0) inst->noteOnFrom (e.note, e.velocity, tn, e.skip); else inst->noteOn (e.note, e.velocity, tn);
                chanAwake[(size_t) jlimit (0, maxChannels - 1, e.channel)] = true;
            }
            else
                inst->noteOff (e.note);
        }
    }
    renderTo (n);
    if (con != nullptr)
    {
        const int nc = jmin (con->getNumChannels(), (int) channels.size(), (int) maxChannels);
        std::array<const float*, maxChannels> L {}, R {};
        std::array<bool, maxChannels> mono {};
        for (int c = 0; c < nc; ++c)
        {
            if (! conActive[(size_t) c]) continue;
            if (pos < n) { conIn.clear (2 * c, pos, n - pos); conIn.clear (2 * c + 1, pos, n - pos); }
            L[(size_t) c] = conIn.getReadPointer (2 * c); R[(size_t) c] = conIn.getReadPointer (2 * c + 1);
        }
        con->process (L.data(), R.data(), mono.data(), n, conOut.getWritePointer (0), conOut.getWritePointer (1));
        mix.addFrom (0, 0, conOut, 0, 0, n);
        mix.addFrom (1, 0, conOut, 1, 0, n);
    }
    {   // escucha previa
        {
            const SpinLock::ScopedTryLockType sl (previewLock);
            if (sl.isLocked() && previewNew) { previewPlaying = previewData; previewNew = false; previewPos = 0.0; }
        }
        if (previewPlaying != nullptr)
        {
            const auto& pb = *previewPlaying;
            const double step = previewRate / deviceRate;
            const int len = pb.getNumSamples();
            for (int i = 0; i < n && previewPos < len - 1; ++i)
            {
                const int k = (int) previewPos;
                const float f = (float) (previewPos - k);
                for (int c = 0; c < 2; ++c)
                {
                    const float* d = pb.getReadPointer (jmin (c, pb.getNumChannels() - 1));
                    mix.addSample (c, i, d[k] + (d[k + 1] - d[k]) * f);
                }
                previewPos += step;
            }
            if (previewPos >= len - 1) previewPlaying = nullptr;
        }
    }

    if (auto* mfx = masterFx.load(); mfx != nullptr && ! mfx->isEmpty())
        mfx->process (mix, n);
    outputStage.setColourAmount (engineColour.load());
    outputStage.process (mix, 0, n);
    const float g = masterLevel.load();
    for (int ch = 0; ch < dest.getNumChannels(); ++ch)
    {
        dest.copyFrom (ch, 0, mix, jmin (ch, 1), 0, n);
        dest.applyGain (ch, 0, n, g);
    }
    for (int c = 0; c < 2; ++c) { const float pk = mix.getMagnitude (c, 0, n) * g; if (pk > masterPeak[(size_t) c].load()) masterPeak[(size_t) c] = pk; }
    {
        const auto *l = mix.getReadPointer (0), *r = mix.getReadPointer (1);
        int at = scopePos.load();
        for (int i = 0; i < n; ++i) { scope[(size_t) at] = (l[i] + r[i]) * 0.5f * g; at = (at + 1) & 1023; }
        scopePos = at;
    }
    clk.advance (n);

    // carga de procesamiento (para el monitor): fraccion del tiempo real del bloque
    const double tps = (double) Time::getHighResolutionTicksPerSecond();
    const double blockSec = n / jmax (1.0, deviceRate);
    for (size_t ci = 0; ci < channels.size() && ci < (size_t) maxChannels; ++ci)
    {
        const float l = (float) (chanTicks[ci] / tps / blockSec);
        channelLoad[ci] = channelLoad[ci].load() * 0.9f + l * 0.1f;
    }
    const float total = (float) ((double) (Time::getHighResolutionTicks() - procStart) / tps / blockSec);
    seqLoad = seqLoad.load() * 0.9f + total * 0.1f;
}
}
