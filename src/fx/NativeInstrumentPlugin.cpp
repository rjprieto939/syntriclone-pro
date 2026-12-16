#include "fx/NativeInstrumentPlugin.h"
#include "fx/NativeInserts.h"

namespace syntri::fx
{
using namespace juce;

namespace
{
    /** Parametro del host enlazado al valor del sinte (la fuente de verdad es el sinte: panel, presets y
        automatizacion ven siempre lo mismo). */
    class InstParam : public AudioPluginInstance::HostedParameter
    {
    public:
        InstParam (seq::ParamInstrument& s, int i) : synth (s), index (i), info (s.getParamInfo()[(size_t) i]) {}
        String getParameterID() const override { return info.id; }
        float getValue() const override { return toNorm (synth.get (index)); }
        void setValue (float v) override { synth.set (index, fromNorm (v)); }
        float getDefaultValue() const override { return toNorm (info.def); }
        String getName (int maxLen) const override { return ((info.group.isNotEmpty() ? info.group + " " : String()) + info.name).substring (0, maxLen); }
        String getLabel() const override { return info.unit; }
        int getNumSteps() const override { return info.choices.isEmpty() ? AudioProcessor::getDefaultNumParameterSteps() : info.choices.size(); }
        bool isDiscrete() const override { return ! info.choices.isEmpty(); }
        StringArray getAllValueStrings() const override { return info.choices; }
        String getText (float v, int) const override
        {
            const float x = fromNorm (v);
            if (! info.choices.isEmpty()) return info.choices[jlimit (0, info.choices.size() - 1, roundToInt (x))];
            return String (x, info.decimals) + (info.unit.isNotEmpty() ? " " + info.unit : String());
        }
        float getValueForText (const String& t) const override
        {
            if (! info.choices.isEmpty()) return toNorm ((float) jmax (0, info.choices.indexOf (t)));
            return toNorm (t.getFloatValue());
        }

    private:
        seq::ParamInstrument& synth;
        int index;
        seq::SynthParamInfo info;
        float toNorm (float x) const { return info.max > info.min ? jlimit (0.0f, 1.0f, (x - info.min) / (info.max - info.min)) : 0.0f; }
        float fromNorm (float v) const
        {
            float x = info.min + jlimit (0.0f, 1.0f, v) * (info.max - info.min);
            if (! info.choices.isEmpty()) x = std::round (x);
            return x;
        }
    };
}

std::function<AudioProcessorEditor* (NativeInstrumentPlugin&)>& NativeInstrumentPlugin::editorFactory()
{
    static std::function<AudioProcessorEditor* (NativeInstrumentPlugin&)> f;
    return f;
}

NativeInstrumentPlugin::NativeInstrumentPlugin (const String& id, std::unique_ptr<seq::ParamInstrument> s)
    : AudioPluginInstance (BusesProperties().withOutput ("Salida", AudioChannelSet::stereo(), true)),
      typeId (id), inst (std::move (s))
{
    for (int i = 0; i < inst->numParams(); ++i)
        addHostedParameter (std::make_unique<InstParam> (*inst, i));
    panelNotes.reset (44100.0);
}

NativeInstrumentPlugin::~NativeInstrumentPlugin() = default;

const String NativeInstrumentPlugin::getName() const { return inst->getTypeName(); }

void NativeInstrumentPlugin::fillInPluginDescription (PluginDescription& d) const
{
    d.name = d.descriptiveName = seq::nativeSynthName (typeId);
    d.pluginFormatName = nativeFormatName;
    d.category = "Instrumento nativo";
    d.manufacturerName = "XStudio";
    d.version = "1.0";
    d.fileOrIdentifier = nativeInstrumentPrefix + typeId;
    d.uniqueId = d.deprecatedUid = ("inst:" + typeId).hashCode();
    d.isInstrument = true;
    d.numInputChannels = 0;
    d.numOutputChannels = 2;
}

bool NativeInstrumentPlugin::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainInputChannels() == 0 && l.getMainOutputChannelSet() == AudioChannelSet::stereo();
}

void NativeInstrumentPlugin::prepareToPlay (double sr, int bs)
{
    inst->prepare (sr, jmax (16, bs));
    panelNotes.reset (sr);
    panelBuf.ensureSize (512);
    sustain = false;
    heldBySustain.fill (false);
}

void NativeInstrumentPlugin::playNote (int note, int velocity)
{
    auto m = velocity > 0 ? MidiMessage::noteOn (1, note, (uint8) jlimit (1, 127, velocity)) : MidiMessage::noteOff (1, note);
    m.setTimeStamp (Time::getMillisecondCounterHiRes() * 0.001);
    panelNotes.addMessageToQueue (m);
}

void NativeInstrumentPlugin::handle (const MidiMessage& m)
{
    if (m.isNoteOn())
    {
        heldBySustain[(size_t) m.getNoteNumber()] = false;
        inst->noteOn (m.getNoteNumber(), m.getVelocity());
    }
    else if (m.isNoteOff())
    {
        if (sustain) heldBySustain[(size_t) m.getNoteNumber()] = true;
        else inst->noteOff (m.getNoteNumber());
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        inst->allNotesOff();
        heldBySustain.fill (false);
        sustain = false;
    }
    else if (m.isSustainPedalOn())
        sustain = true;
    else if (m.isSustainPedalOff())
    {
        sustain = false;
        for (int k = 0; k < 128; ++k)
            if (heldBySustain[(size_t) k]) { heldBySustain[(size_t) k] = false; inst->noteOff (k); }
    }
    else if (m.isPitchWheel())
        inst->pitchBend ((float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f);
    else if (m.isController())
        inst->controller (m.getControllerNumber(), m.getControllerValue());
}

void NativeInstrumentPlugin::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (n <= 0 || buffer.getNumChannels() < 2)
        return;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                inst->setTempo (*bpm);
    panelNotes.removeNextBlockOfMessages (panelBuf, n);
    if (! panelBuf.isEmpty())
        midi.addEvents (panelBuf, 0, n, 0);

    int pos = 0;
    for (const auto meta : midi)
    {
        const int t = jlimit (0, n, meta.samplePosition);
        if (t > pos)
        {
            inst->render (buffer, pos, t - pos);
            pos = t;
        }
        handle (meta.getMessage());
    }
    if (pos < n)
        inst->render (buffer, pos, n - pos);
}

AudioProcessorEditor* NativeInstrumentPlugin::createEditor()
{
    if (auto& f = editorFactory())
        if (auto* e = f (*this))
            return e;
    return new GenericAudioProcessorEditor (*this);
}

int NativeInstrumentPlugin::getNumPrograms() { return jmax (1, (int) inst->allPresets().size()); }

int NativeInstrumentPlugin::getCurrentProgram()
{
    const auto ps = inst->allPresets();
    for (size_t i = 0; i < ps.size(); ++i)
        if (ps[i].name == inst->presetName) return (int) i;
    return 0;
}

void NativeInstrumentPlugin::setCurrentProgram (int i)
{
    const auto ps = inst->allPresets();
    if (isPositiveAndBelow (i, (int) ps.size()))
        inst->applyPreset (ps[(size_t) i].name);
}

const String NativeInstrumentPlugin::getProgramName (int i)
{
    const auto ps = inst->allPresets();
    return isPositiveAndBelow (i, (int) ps.size()) ? ps[(size_t) i].name : String ("Init");
}

void NativeInstrumentPlugin::getStateInformation (MemoryBlock& mb)
{
    XmlElement x ("NATIVEINST");
    x.setAttribute ("type", typeId);
    x.setAttribute ("preset", inst->presetName);
    const auto& info = inst->getParamInfo();
    for (int i = 0; i < (int) info.size(); ++i)
    {
        auto* p = x.createNewChildElement ("P");
        p->setAttribute ("id", info[(size_t) i].id);
        p->setAttribute ("v", (double) inst->get (i));
    }
    if (auto extra = inst->getExtraState(); extra.isNotEmpty())
        x.setAttribute ("extra", extra);
    copyXmlToBinary (x, mb);
}

void NativeInstrumentPlugin::setStateInformation (const void* d, int n)
{
    auto x = getXmlFromBinary (d, n);
    if (x == nullptr || ! x->hasTagName ("NATIVEINST"))
        return;
    inst->presetName = x->getStringAttribute ("preset", inst->presetName);
    for (auto* p : x->getChildWithTagNameIterator ("P"))
        inst->set (p->getStringAttribute ("id"), (float) p->getDoubleAttribute ("v"));
    if (x->hasAttribute ("extra"))
        inst->setExtraState (x->getStringAttribute ("extra"));
}

// ============================================================================
Array<PluginDescription> nativeInstrumentDescriptions()
{
    Array<PluginDescription> out;
    for (auto& id : seq::nativeSynthIds())
    {
        if (id == "sampler") continue;   // el sampler necesita sus muestras del canal de Crear
        PluginDescription d;
        d.name = d.descriptiveName = seq::nativeSynthName (id);
        d.pluginFormatName = nativeFormatName;
        d.category = "Instrumento nativo";
        d.manufacturerName = "XStudio";
        d.version = "1.0";
        d.fileOrIdentifier = nativeInstrumentPrefix + id;
        d.uniqueId = d.deprecatedUid = ("inst:" + id).hashCode();
        d.isInstrument = true;
        d.numInputChannels = 0;
        d.numOutputChannels = 2;
        out.add (d);
    }
    return out;
}

std::unique_ptr<AudioPluginInstance> createNativeInstrument (const PluginDescription& d)
{
    if (! d.fileOrIdentifier.startsWith (nativeInstrumentPrefix))
        return nullptr;
    const auto id = d.fileOrIdentifier.fromFirstOccurrenceOf (nativeInstrumentPrefix, false, false);
    auto s = seq::createNativeSynth (id);
    if (s == nullptr)
        return nullptr;
    return std::make_unique<NativeInstrumentPlugin> (id, std::move (s));
}
}
