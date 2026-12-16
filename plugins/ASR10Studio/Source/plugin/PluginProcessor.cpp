#include "plugin/PluginProcessor.h"
#include "gui/Asr10Studio.h"

namespace asr10
{
using namespace juce;

Asr10Processor::Asr10Processor()
    : AudioProcessor (BusesProperties().withOutput ("Salida", AudioChannelSet::stereo(), true)
                                       .withInput ("Entrada de sampleo", AudioChannelSet::stereo(), false))
{
    const auto f = Asr10Host::savedFolder();
    if (f.isDirectory()) { String msg; host.loadFolder (f, msg); }
}

Asr10Processor::~Asr10Processor() = default;

bool Asr10Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == AudioChannelSet::stereo()
        && (l.getMainInputChannelSet().isDisabled() || l.getMainInputChannelSet() == AudioChannelSet::stereo());
}

void Asr10Processor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    // fase 1: el MIDI llega al teclado de la maquina; el audio (OTTO/ESP) llega en la fase 3
    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (msg.isNoteOn()) host.panel().key (msg.getNoteNumber(), msg.getVelocity());
        else if (msg.isNoteOff()) host.panel().key (msg.getNoteNumber(), 0);
        else if (msg.isAftertouch()) host.panel().pressure (msg.getNoteNumber(), msg.getAfterTouchValue());
    }
    buffer.clear();
}

void Asr10Processor::getStateInformation (MemoryBlock& mb)
{
    XmlElement x ("ASR10STATE");
    x.setAttribute ("romFolder", Asr10Host::savedFolder().getFullPathName());
    copyXmlToBinary (x, mb);
}

void Asr10Processor::setStateInformation (const void* d, int n)
{
    if (auto x = getXmlFromBinary (d, n))
    {
        const File f (x->getStringAttribute ("romFolder"));
        if (f.isDirectory() && ! host.isRunning()) { String msg; host.loadFolder (f, msg); }
    }
}

namespace
{
    class Asr10Editor : public AudioProcessorEditor
    {
    public:
        explicit Asr10Editor (Asr10Processor& p) : AudioProcessorEditor (p), studio (p.host)
        {
            addAndMakeVisible (studio);
            setResizable (true, true);
            setResizeLimits (900, 360, 2400, 1000);
            setSize (1400, 530);
        }
        void resized() override { studio.setBounds (getLocalBounds()); }
    private:
        Asr10Studio studio;
    };
}

AudioProcessorEditor* Asr10Processor::createEditor() { return new Asr10Editor (*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new asr10::Asr10Processor(); }
