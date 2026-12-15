#include "seq/PolyMemorySynth.h"

namespace syntri::seq
{
using namespace juce;

PolyMemorySynth::PolyMemorySynth()
{
    initParams();
    programs.load();
    applyPreset (getPresets().front().name);
    events.reserve (256);
}

const std::vector<SynthParamInfo>& PolyMemorySynth::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info = [] {
        std::vector<SynthParamInfo> v;
        for (auto& s : pm::paramSpecs())
        {
            SynthParamInfo p;
            p.id = s.id; p.name = s.name; p.unit = s.unit; p.min = s.min; p.max = s.max; p.def = s.def; p.choices = s.choices;
            p.decimals = s.isChoice() ? 0 : 1; p.group = s.section;
            v.push_back (p);
        }
        return v;
    }();
    return info;
}

std::vector<SynthPresetValues> PolyMemorySynth::getPresets() const
{
    std::vector<SynthPresetValues> out;
    const auto& f = pm::factoryPrograms();
    for (int i = 0; i < (int) f.size(); ++i)
    {
        SynthPresetValues p;
        p.name = String (i).paddedLeft ('0', 2) + " " + f[(size_t) i].name;
        for (auto& [k, x] : f[(size_t) i].values) if (k != "master" && k != "oversampling") p.values.push_back ({ k, x });
        out.push_back (p);
    }
    return out;
}

void PolyMemorySynth::prepare (double rate, int maxBlock)
{
    synth.prepare (rate, maxBlock);
    tmp.setSize (2, jmax (512, maxBlock));
    buf.resize ((size_t) numParams());
}

void PolyMemorySynth::noteOn (int note, int, int tuneSemis)
{
    const SpinLock::ScopedLockType sl (eventLock);
    events.push_back ({ jlimit (0, 127, note + tuneSemis), true });
    pending = (int) events.size();
}

void PolyMemorySynth::noteOff (int note)
{
    const SpinLock::ScopedLockType sl (eventLock);
    events.push_back ({ note, false });
    pending = (int) events.size();
}

void PolyMemorySynth::allNotesOff()
{
    const SpinLock::ScopedLockType sl (eventLock);
    events.push_back ({ -1, false });
    pending = (int) events.size();
}

void PolyMemorySynth::controller (int cc, int value)
{
    if (cc == 1) wheelMod = value / 127.0f;
    if (cc == 64) { sustainDown = value >= 64; sustainChanged = true; }
}

void PolyMemorySynth::render (AudioBuffer<float>& out, int start, int n)
{
    if (buf.size() != (size_t) numParams()) buf.resize ((size_t) numParams());
    for (int i = 0; i < numParams(); ++i) buf[(size_t) i] = get (i);
    synth.setValues (buf.data());
    synth.setTransport (tempo, isPlaying, beatPos);
    {
        // las notas llegan en el mismo hilo de audio (secuenciador) o desde el panel: cola corta
        const SpinLock::ScopedTryLockType sl (eventLock);
        if (sl.isLocked())
        {
            for (auto& e : events)
            {
                if (e.note < 0) synth.allNotesOff();
                else if (e.on) synth.noteOn (e.note, 1.0f);
                else synth.noteOff (e.note);
            }
            events.clear();
            pending = 0;
        }
    }
    if (sustainChanged.exchange (false)) synth.sustain (sustainDown.load());
    const float bend = jlimit (-1.0f, 1.0f, wheelPitch.load()), mod = jmax (wheelMod.load(), modWheel.load());
    if (bend != lastPitch) { lastPitch = bend; synth.pitchWheel (bend); }
    if (mod != lastMod) { lastMod = mod; synth.modWheel (mod); }
    for (int done = 0; done < n;)
    {
        const int m = jmin (tmp.getNumSamples(), n - done);
        tmp.clear (0, m);
        synth.render (tmp.getWritePointer (0), tmp.getWritePointer (1), m);
        for (int ch = 0; ch < jmin (2, out.getNumChannels()); ++ch) out.addFrom (ch, start + done, tmp, ch, 0, m);
        done += m;
    }
}

String PolyMemorySynth::getExtraState() const
{
    StringArray ch; for (int c : synth.chordIntervals()) ch.add (String (c));
    return "program=" + String (program) + ";chord=" + ch.joinIntoString (",");
}

void PolyMemorySynth::setExtraState (const String& s)
{
    for (auto& part : StringArray::fromTokens (s, ";", ""))
    {
        if (part.startsWith ("program=")) program = jlimit (0, 99, part.fromFirstOccurrenceOf ("=", false, false).getIntValue());
        if (part.startsWith ("chord="))
        {
            std::vector<int> ch;
            for (auto& t : StringArray::fromTokens (part.fromFirstOccurrenceOf ("=", false, false), ",", "")) if (t.isNotEmpty()) ch.push_back (t.getIntValue());
            synth.setChordIntervals (ch);
        }
    }
}
}
