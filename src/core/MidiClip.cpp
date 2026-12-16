#include "core/MidiClip.h"

namespace syntri
{
using namespace juce;

namespace midiclip
{
void collectEvents (const MidiClipData& d, double clipStart, double offset, double length, double sr,
                    int64 blockStart, int n, MidiBuffer& out)
{
    if (n <= 0 || d.notes.empty())
        return;
    const int64 blockEnd = blockStart + n;
    const auto toSample = [&] (double srcTime) { return (int64) std::llround ((clipStart + srcTime - offset) * sr); };
    const int64 clipEndS = (int64) std::llround ((clipStart + length) * sr);
    if (clipEndS <= blockStart || (int64) std::llround (clipStart * sr) >= blockEnd)
        return;
    // primero los apagados (asi una nota repetida en la misma muestra vuelve a sonar)
    for (auto& nt : d.notes)
    {
        if (nt.start + nt.length <= offset || nt.start >= offset + length)
            continue;
        const int64 on = toSample (jmax (nt.start, offset));
        const int64 off = jmin (clipEndS, jmax (on + 1, toSample (nt.start + nt.length)));
        if (off >= blockStart && off < blockEnd)
            out.addEvent (MidiMessage::noteOff (1, jlimit (0, 127, nt.note)), (int) (off - blockStart));
    }
    for (auto& nt : d.notes)
    {
        if (nt.start < offset || nt.start >= offset + length)
            continue;   // las que empiezan antes del recorte no se disparan a mitad
        const int64 on = toSample (nt.start);
        if (on >= blockStart && on < blockEnd)
            out.addEvent (MidiMessage::noteOn (1, jlimit (0, 127, nt.note), (uint8) jlimit (1, 127, nt.velocity)), (int) (on - blockStart));
    }
}

void sortNotes (MidiClipData& d)
{
    std::stable_sort (d.notes.begin(), d.notes.end(), [] (const MidiNote& a, const MidiNote& b) {
        return a.start < b.start || (a.start == b.start && a.note < b.note);
    });
}

String toString (const MidiClipData& d)
{
    String s;
    s.preallocateBytes (d.notes.size() * 24);
    for (auto& n : d.notes)
        s << String (n.start, 6) << ',' << String (n.length, 6) << ',' << n.note << ',' << n.velocity << ';';
    return s;
}

std::shared_ptr<MidiClipData> fromString (const String& s)
{
    auto d = std::make_shared<MidiClipData>();
    for (auto& tok : StringArray::fromTokens (s, ";", {}))
    {
        auto p = StringArray::fromTokens (tok, ",", {});
        if (p.size() < 4) continue;
        MidiNote n;
        n.start = jmax (0.0, p[0].getDoubleValue());
        n.length = jmax (0.001, p[1].getDoubleValue());
        n.note = jlimit (0, 127, p[2].getIntValue());
        n.velocity = jlimit (1, 127, p[3].getIntValue());
        d->notes.push_back (n);
    }
    sortNotes (*d);
    return d;
}

std::shared_ptr<MidiClipData> fromMidiFile (const File& f, double& bpm, String& error)
{
    FileInputStream in (f);
    MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in))
    {
        error = "No se pudo leer el archivo MIDI " + f.getFileName();
        return nullptr;
    }
    bpm = 120.0;
    MidiMessageSequence tempos;
    mf.findAllTempoEvents (tempos);
    if (tempos.getNumEvents() > 0)
        if (auto spq = tempos.getEventPointer (0)->message.getTempoSecondsPerQuarterNote(); spq > 0.0)
            bpm = jlimit (20.0, 400.0, 60.0 / spq);
    mf.convertTimestampTicksToSeconds();
    auto d = std::make_shared<MidiClipData>();
    d->name = f.getFileNameWithoutExtension();
    for (int t = 0; t < mf.getNumTracks(); ++t)
    {
        MidiMessageSequence seqCopy (*mf.getTrack (t));
        seqCopy.updateMatchedPairs();
        for (int i = 0; i < seqCopy.getNumEvents(); ++i)
        {
            auto* e = seqCopy.getEventPointer (i);
            if (! e->message.isNoteOn()) continue;
            MidiNote n;
            n.start = e->message.getTimeStamp();
            const double end = e->noteOffObject != nullptr ? e->noteOffObject->message.getTimeStamp() : n.start + 0.25;
            n.length = jmax (0.01, end - n.start);
            n.note = e->message.getNoteNumber();
            n.velocity = jlimit (1, 127, (int) e->message.getVelocity());
            d->notes.push_back (n);
        }
    }
    sortNotes (*d);
    if (d->notes.empty())
    {
        error = f.getFileName() + " no tiene notas.";
        return nullptr;
    }
    return d;
}

bool toMidiFile (const MidiClipData& d, double bpm, const File& f)
{
    const int ppq = 960;
    const double ticksPerSec = ppq * bpm / 60.0;
    MidiMessageSequence s;
    s.addEvent (MidiMessage::tempoMetaEvent (roundToInt (60000000.0 / jmax (20.0, bpm))), 0.0);
    for (auto& n : d.notes)
    {
        s.addEvent (MidiMessage::noteOn (1, n.note, (uint8) n.velocity), std::round (n.start * ticksPerSec));
        s.addEvent (MidiMessage::noteOff (1, n.note), std::round ((n.start + n.length) * ticksPerSec));
    }
    s.updateMatchedPairs();
    MidiFile mf;
    mf.setTicksPerQuarterNote (ppq);
    mf.addTrack (s);
    f.deleteFile();
    FileOutputStream out (f);
    return out.openedOk() && mf.writeTo (out);
}

std::shared_ptr<MidiClipData> quantize (const MidiClipData& src, double clipStart, double bpm, const seq::TimingCorrect& tc)
{
    auto d = std::make_shared<MidiClipData> (src);
    const double spt = secondsPerTick (bpm);
    for (auto& n : d->notes)
    {
        const auto tick = (int64) std::llround ((clipStart + n.start) / spt);
        const double q = (double) tc.apply (tick) * spt - clipStart;
        n.start = jmax (0.0, q);
    }
    sortNotes (*d);
    return d;
}
}

// ============================================================================
void MidiRecorder::start (double ms, double sec, double lat)
{
    const ScopedLock sl (lock);
    events.clear();
    events.reserve (4096);
    anchorMs = ms;
    anchorSec = sec;
    latency = jmax (0.0, lat);
    active = true;
}

void MidiRecorder::handleIncomingMidiMessage (MidiInput*, const MidiMessage& m)
{
    // JUCE marca los mensajes de entrada con el reloj de alta resolucion (en segundos)
    add (m, m.getTimeStamp() > 0.0 ? m.getTimeStamp() * 1000.0 : Time::getMillisecondCounterHiRes());
}

void MidiRecorder::add (const MidiMessage& m, double clockMs)
{
    if (! active.load())
        return;
    if (! (m.isNoteOnOrOff() || m.isSustainPedalOn() || m.isSustainPedalOff()))
        return;
    const ScopedLock sl (lock);
    const double t = anchorSec + (clockMs - anchorMs) * 0.001 - latency;
    events.emplace_back (t, m);
}

std::shared_ptr<MidiClipData> MidiRecorder::stop (double clipStart, double endSec)
{
    active = false;
    std::vector<std::pair<double, MidiMessage>> ev;
    {
        const ScopedLock sl (lock);
        ev.swap (events);
    }
    std::stable_sort (ev.begin(), ev.end(), [] (auto& a, auto& b) { return a.first < b.first; });
    auto d = std::make_shared<MidiClipData>();
    std::array<int, 128> openIdx;
    openIdx.fill (-1);
    std::array<bool, 128> pendingOff {};
    bool sustain = false;
    auto close = [&] (int note, double t) {
        if (openIdx[(size_t) note] >= 0)
        {
            auto& n = d->notes[(size_t) openIdx[(size_t) note]];
            n.length = jmax (0.01, t - clipStart - n.start);
            openIdx[(size_t) note] = -1;
        }
        pendingOff[(size_t) note] = false;
    };
    for (auto& [t, m] : ev)
    {
        if (m.isSustainPedalOn()) { sustain = true; continue; }
        if (m.isSustainPedalOff())
        {
            sustain = false;
            for (int k = 0; k < 128; ++k) if (pendingOff[(size_t) k]) close (k, t);
            continue;
        }
        const int k = m.getNoteNumber();
        if (m.isNoteOn())
        {
            close (k, t);   // la misma nota otra vez: cierra la anterior
            MidiNote n;
            n.start = jmax (0.0, t - clipStart);
            n.note = k;
            n.velocity = jlimit (1, 127, (int) m.getVelocity());
            n.length = 0.0;
            openIdx[(size_t) k] = (int) d->notes.size();
            d->notes.push_back (n);
        }
        else if (sustain)
            pendingOff[(size_t) k] = openIdx[(size_t) k] >= 0;
        else
            close (k, t);
    }
    for (int k = 0; k < 128; ++k) close (k, jmax (endSec, clipStart + 0.01));
    midiclip::sortNotes (*d);
    return d;
}
}
