#include "PluginProcessor.h"
#include "VSPanel.h"
#if JucePlugin_Build_Standalone
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

using namespace juce;

AudioProcessorValueTreeState::ParameterLayout VocalStudioProcessor::layout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    for (auto& s : vs::paramSpecs())
    {
        if (s.isChoice()) l.add (std::make_unique<AudioParameterChoice> (ParameterID { s.id, 1 }, s.name, s.choices, (int) s.def));
        else
        {
            NormalisableRange<float> r (s.min, s.max);
            if (s.skewMid > s.min && s.skewMid < s.max) r.setSkewForCentre (s.skewMid);
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { s.id, 1 }, s.name, r, s.def, AudioParameterFloatAttributes().withLabel (s.unit)));
        }
    }
    return l;
}

VocalStudioProcessor::VocalStudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true).withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "VocalStudio", layout())
{
    for (auto& s : vs::paramSpecs()) { ordered.push_back (apvts.getParameter (s.id)); raw.push_back (apvts.getRawParameterValue (s.id)); }
    values.resize (ordered.size());
    eng.slots = &slotHost;
    writerThread.startThread();
}

VocalStudioProcessor::~VocalStudioProcessor()
{
    stopRecording();
    writerThread.stopThread (2000);
}

bool VocalStudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (out == AudioChannelSet::stereo() || out == AudioChannelSet::mono()) && (in == out || (in == AudioChannelSet::mono() && out == AudioChannelSet::stereo()));
}

void VocalStudioProcessor::prepareToPlay (double sr, int bs)
{
    rate = sr;
    eng.prepare (sr, jmax (32, bs));
    slotHost.prepare (sr, jmax (32, bs));
    setLatencySamples (eng.latencySamples());
}

void VocalStudioProcessor::setReal (int i, float v)
{
    if (i < 0 || i >= (int) ordered.size()) return;
    ordered[(size_t) i]->setValueNotifyingHost (ordered[(size_t) i]->convertTo0to1 (v));
}

void VocalStudioProcessor::setCurrentProgram (int i)
{
    const auto& f = vs::factoryPresets();
    currentProgram = jlimit (0, (int) f.size() - 1, i);
    applyPreset (f[(size_t) currentProgram]);
}

const String VocalStudioProcessor::getProgramName (int i)
{
    const auto& f = vs::factoryPresets();
    return i >= 0 && i < (int) f.size() ? f[(size_t) i].name : String();
}

void VocalStudioProcessor::processBlock (AudioBuffer<float>& b, MidiBuffer&)
{
    ScopedNoDenormals nd;
    if (getTotalNumInputChannels() == 1 && b.getNumChannels() > 1) b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto t = pos->getBpm()) eng.setTempo (*t);
    for (size_t i = 0; i < raw.size(); ++i) values[i] = raw[i]->load();
    eng.process (b, values.data());
    const int n = b.getNumSamples();
    // grabador: la voz procesada (sin el beat)
    if (recording.load())
    {
        const SpinLock::ScopedTryLockType sl (writerLock);
        if (sl.isLocked() && writer != nullptr) { writer->write (b.getArrayOfReadPointers(), n); recSamples += n; }
    }
    // reproductor del beat (se oye por la salida, no se graba)
    if (playing.load())
    {
        const SpinLock::ScopedTryLockType sl (beatLock);
        if (sl.isLocked() && beat != nullptr && beat->getNumSamples() > 0)
        {
            const float g = beatGain.load();
            auto pos = beatPos.load();
            for (int i = 0; i < n; ++i)
            {
                if (pos >= beat->getNumSamples()) pos = 0;
                for (int c = 0; c < b.getNumChannels(); ++c) b.addSample (c, i, beat->getSample (jmin (c, beat->getNumChannels() - 1), (int) pos) * g);
                ++pos;
            }
            beatPos = pos;
        }
    }
}

bool VocalStudioProcessor::loadBeat (const File& f, String& error)
{
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) { error = "FORMATO NO VALIDO"; return false; }
    const int len = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 600));
    AudioBuffer<float> src (2, len);
    r->read (&src, 0, len, 0, true, true);
    // remuestreo a la frecuencia del dispositivo
    const double ratio = r->sampleRate / jmax (1.0, rate);
    const int outLen = (int) (len / ratio);
    auto out = std::make_shared<AudioBuffer<float>> (2, jmax (1, outLen));
    for (int c = 0; c < 2; ++c)
    {
        LagrangeInterpolator li;
        li.process (ratio, src.getReadPointer (c), out->getWritePointer (c), outLen);
    }
    {
        const SpinLock::ScopedLockType sl (beatLock);
        beat = out;
        beatPos = 0;
    }
    beatFile = f.getFileNameWithoutExtension();
    return true;
}

bool VocalStudioProcessor::startRecording (String& error)
{
    auto dir = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("VocalStudio").getChildFile ("Grabaciones");
    dir.createDirectory();
    lastRec = dir.getNonexistentChildFile ("Voz_" + Time::getCurrentTime().formatted ("%Y-%m-%d_%H-%M-%S"), ".wav");
    WavAudioFormat wav;
    auto os = lastRec.createOutputStream();
    if (os == nullptr) { error = "NO SE PUEDE ESCRIBIR"; return false; }
    std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, 2, 24, {}, 0));
    if (w == nullptr) { error = "ERROR DEL GRABADOR"; return false; }
    os.release();
    {
        const SpinLock::ScopedLockType sl (writerLock);
        writer = std::make_unique<AudioFormatWriter::ThreadedWriter> (w.release(), writerThread, 32768);
    }
    recSamples = 0;
    recording = true;
    return true;
}

void VocalStudioProcessor::stopRecording()
{
    recording = false;
    std::unique_ptr<AudioFormatWriter::ThreadedWriter> old;
    { const SpinLock::ScopedLockType sl (writerLock); old = std::move (writer); }
}

void VocalStudioProcessor::showAudioSettings()
{
   #if JucePlugin_Build_Standalone
    if (auto* holder = StandalonePluginHolder::getInstance()) holder->showAudioSettingsDialog();
   #endif
}

AudioProcessorEditor* VocalStudioProcessor::createEditor() { return new vs::Editor (*this, *this); }

void VocalStudioProcessor::getStateInformation (MemoryBlock& mb)
{
    auto st = apvts.copyState();
    st.setProperty ("extra", extraState(), nullptr);
    if (auto x = st.createXml()) copyXmlToBinary (*x, mb);
}

void VocalStudioProcessor::setStateInformation (const void* d, int n)
{
    if (auto x = getXmlFromBinary (d, n))
    {
        auto st = ValueTree::fromXml (*x);
        if (! st.hasType (apvts.state.getType())) return;
        apvts.replaceState (st);
        setExtraState (st.getProperty ("extra").toString());
    }
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VocalStudioProcessor(); }
