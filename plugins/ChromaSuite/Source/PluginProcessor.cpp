#include "PluginProcessor.h"
#include "ChromaEditor.h"

using namespace juce;

AudioProcessorValueTreeState::ParameterLayout ChromaSuiteProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    for (auto& s : chroma::paramSpecs())
    {
        if (s.isChoice())
            l.add (std::make_unique<AudioParameterChoice> (ParameterID { s.id, 1 }, s.name, s.choices, (int) s.def));
        else
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { s.id, 1 }, s.name, NormalisableRange<float> (s.min, s.max), s.def,
                                                          AudioParameterFloatAttributes().withLabel (s.unit)));
    }
    return l;
}

ChromaSuiteProcessor::ChromaSuiteProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true).withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ChromaSuite", createLayout())
{
    for (auto& s : chroma::paramSpecs())
    {
        ordered.push_back (apvts.getParameter (s.id));
        raw.push_back (apvts.getRawParameterValue (s.id));
    }
    values.resize (ordered.size());
    store.load();
    eng.requestParam = [this] (int i, float v) { setReal (i, v); };
}

bool ChromaSuiteProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (out == AudioChannelSet::stereo() || out == AudioChannelSet::mono()) && (in == out || (in == AudioChannelSet::mono() && out == AudioChannelSet::stereo()));
}

void ChromaSuiteProcessor::prepareToPlay (double sr, int bs) { eng.prepare (sr, jmax (32, bs)); }

void ChromaSuiteProcessor::processBlock (AudioBuffer<float>& b, MidiBuffer&)
{
    ScopedNoDenormals nd;
    // entrada mono -> estereo
    if (getTotalNumInputChannels() == 1 && b.getNumChannels() > 1) b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());
    double bpm = 0, ppq = 0; bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto t = pos->getBpm()) bpm = *t;
            if (auto p = pos->getPpqPosition()) ppq = *p;
            playing = pos->getIsPlaying();
        }
    eng.setHostInfo (bpm, playing, ppq);
    for (size_t i = 0; i < raw.size(); ++i) values[i] = raw[i]->load();
    eng.process (b, values.data());
}

float ChromaSuiteProcessor::getReal (int i) const { return i >= 0 && i < (int) raw.size() ? raw[(size_t) i]->load() : 0.0f; }

void ChromaSuiteProcessor::setReal (int i, float v)
{
    if (i < 0 || i >= (int) ordered.size()) return;
    auto* p = ordered[(size_t) i];
    p->setValueNotifyingHost (p->convertTo0to1 (v));
}
void ChromaSuiteProcessor::beginEdit (int i) { if (i >= 0 && i < (int) ordered.size()) ordered[(size_t) i]->beginChangeGesture(); }
void ChromaSuiteProcessor::endEdit (int i) { if (i >= 0 && i < (int) ordered.size()) ordered[(size_t) i]->endChangeGesture(); }

const String ChromaSuiteProcessor::getProgramName (int i)
{
    const auto& p = store.get (i);
    return chroma::Presets::slotName (i) + " " + (p.has_value() ? p->name : String ("(vacio)"));
}

AudioProcessorEditor* ChromaSuiteProcessor::createEditor() { return new chroma::Editor (*this, *this); }

void ChromaSuiteProcessor::getStateInformation (MemoryBlock& mb)
{
    auto st = apvts.copyState();
    st.setProperty ("presetSlot", currentPreset, nullptr);
    st.setProperty ("presetName", currentPresetName, nullptr);
    st.setProperty ("gesture", eng.gestureState() == chroma::Engine::gPlaying ? JSON::toString (eng.gestureToVar(), true) : String(), nullptr);
    if (auto x = st.createXml()) copyXmlToBinary (*x, mb);
}

void ChromaSuiteProcessor::setStateInformation (const void* d, int n)
{
    if (auto x = getXmlFromBinary (d, n))
    {
        auto st = ValueTree::fromXml (*x);
        if (! st.hasType (apvts.state.getType())) return;
        apvts.replaceState (st);
        currentPreset = (int) st.getProperty ("presetSlot", 0);
        currentPresetName = st.getProperty ("presetName", currentPresetName).toString();
        const String g = st.getProperty ("gesture").toString();
        if (g.isNotEmpty()) eng.gestureFromVar (JSON::parse (g)); else eng.gestureClear();
    }
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChromaSuiteProcessor(); }
