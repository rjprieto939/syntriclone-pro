#include "PluginProcessor.h"
#include "PMPanel.h"

using namespace juce;

AudioProcessorValueTreeState::ParameterLayout PolyMemoryProcessor::layout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    for (auto& s : pm::paramSpecs())
    {
        if (s.isChoice()) l.add (std::make_unique<AudioParameterChoice> (ParameterID { s.id, 1 }, s.name, s.choices, (int) s.def));
        else l.add (std::make_unique<AudioParameterFloat> (ParameterID { s.id, 1 }, s.name, NormalisableRange<float> (s.min, s.max), s.def, AudioParameterFloatAttributes().withLabel (s.unit)));
    }
    return l;
}

PolyMemoryProcessor::PolyMemoryProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PolyMemory", layout())
{
    for (auto& s : pm::paramSpecs()) { ordered.push_back (apvts.getParameter (s.id)); raw.push_back (apvts.getRawParameterValue (s.id)); }
    values.resize (ordered.size());
    store.load();
    loadProgram (0);
}

bool PolyMemoryProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == AudioChannelSet::stereo() || out == AudioChannelSet::mono();
}

void PolyMemoryProcessor::prepareToPlay (double sr, int bs) { synth.prepare (sr, bs); }

void PolyMemoryProcessor::setReal (int i, float v)
{
    if (i < 0 || i >= (int) ordered.size()) return;
    ordered[(size_t) i]->setValueNotifyingHost (ordered[(size_t) i]->convertTo0to1 (v));
}

void PolyMemoryProcessor::processBlock (AudioBuffer<float>& b, MidiBuffer& midi)
{
    ScopedNoDenormals nd;
    b.clear();
    for (size_t i = 0; i < raw.size(); ++i) values[i] = raw[i]->load();
    synth.setValues (values.data());
    double bpm = 0, ppq = 0; bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto t = pos->getBpm()) bpm = *t;
            if (auto p = pos->getPpqPosition()) ppq = *p;
            playing = pos->getIsPlaying();
        }
    synth.setTransport (bpm, playing, ppq);
    // teclado y ruedas del panel
    { const SpinLock::ScopedTryLockType sl (panelLock); if (sl.isLocked() && ! panelMidi.isEmpty()) { midi.addEvents (panelMidi, 0, -1, 0); panelMidi.clear(); } }
    if (panelPitch.load() != lastPanelPitch) { lastPanelPitch = panelPitch; synth.pitchWheel (lastPanelPitch); }
    if (panelMod.load() != lastPanelMod) { lastPanelMod = panelMod; synth.modWheel (lastPanelMod); }

    const int n = b.getNumSamples();
    float* L = b.getWritePointer (0);
    float* R = b.getNumChannels() > 1 ? b.getWritePointer (1) : nullptr;
    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = jlimit (0, n, meta.samplePosition);
        if (at > pos) { synth.render (L + pos, R ? R + pos : nullptr, at - pos); pos = at; }
        const auto m = meta.getMessage();
        if (m.isNoteOn()) synth.noteOn (m.getNoteNumber(), m.getFloatVelocity());
        else if (m.isNoteOff()) synth.noteOff (m.getNoteNumber());
        else if (m.isPitchWheel()) synth.pitchWheel ((m.getPitchWheelValue() - 8192) / 8192.0f);
        else if (m.isController() && m.getControllerNumber() == 1) synth.modWheel (m.getControllerValue() / 127.0f);
        else if (m.isController() && m.getControllerNumber() == 64) synth.sustain (m.getControllerValue() >= 64);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) synth.allNotesOff();
        else if (m.isProgramChange()) MessageManager::callAsync ([this, p = m.getProgramChangeNumber()] { loadProgram (p % 100); });
    }
    if (pos < n) synth.render (L + pos, R ? R + pos : nullptr, n - pos);
}

AudioProcessorEditor* PolyMemoryProcessor::createEditor() { return new pm::Editor (*this, *this); }

void PolyMemoryProcessor::getStateInformation (MemoryBlock& mb)
{
    auto st = apvts.copyState();
    st.setProperty ("program", program, nullptr);
    st.setProperty ("programName", programName, nullptr);
    StringArray ch; for (int c : synth.chordIntervals()) ch.add (String (c));
    st.setProperty ("chord", ch.joinIntoString (","), nullptr);
    if (auto x = st.createXml()) copyXmlToBinary (*x, mb);
}

void PolyMemoryProcessor::setStateInformation (const void* d, int n)
{
    if (auto x = getXmlFromBinary (d, n))
    {
        auto st = ValueTree::fromXml (*x);
        if (! st.hasType (apvts.state.getType())) return;
        apvts.replaceState (st);
        program = (int) st.getProperty ("program", 0);
        programName = st.getProperty ("programName", programName).toString();
        std::vector<int> ch;
        for (auto& t : StringArray::fromTokens (st.getProperty ("chord").toString(), ",", "")) if (t.isNotEmpty()) ch.push_back (t.getIntValue());
        synth.setChordIntervals (ch);
    }
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PolyMemoryProcessor(); }
