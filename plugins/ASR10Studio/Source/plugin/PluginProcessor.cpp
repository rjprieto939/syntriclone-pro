#include "plugin/PluginProcessor.h"
#include "gui/Asr10Studio.h"

namespace asr10
{
using namespace juce;

Asr10Processor::Asr10Processor()
    : AudioProcessor (BusesProperties().withOutput ("Salida", AudioChannelSet::stereo(), true)
                                       .withInput ("Entrada de sampleo", AudioChannelSet::stereo(), false))
{
    // EPROM y sistemas cargados con la maquina apagada: se enciende con POWER (o al abrir una sesion guardada)
    const auto f = Asr10Host::findRomFolder();
    if (f.isDirectory()) { String msg; host.prepareFolder (f, msg); }
}

Asr10Processor::~Asr10Processor() = default;

bool Asr10Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == AudioChannelSet::stereo()
        && (l.getMainInputChannelSet().isDisabled() || l.getMainInputChannelSet() == AudioChannelSet::stereo());
}

void Asr10Processor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    // el MIDI del DAW entra por el MIDI IN real (DUART, a 31250 baudios): notas, controles, pitch bend,
    // cambios de programa y SysEx, en el canal que tenga configurado el XS-10; su MIDI OUT vuelve al DAW
    for (const auto m : midi) host.midiFromHost (m.getMessage());
    midi.clear();
    host.popMidiOut (midi, 0);
    // la entrada del plugin (si el DAW la conecta) es la entrada de sampleo del XS-10
    if (getTotalNumInputChannels() >= 1)
    {
        const float* inL = buffer.getReadPointer (0);
        const float* inR = buffer.getReadPointer (getTotalNumInputChannels() >= 2 ? 1 : 0);
        host.feedInput (inL, inR, buffer.getNumSamples(), getSampleRate());
    }
    buffer.clear();
    if (buffer.getNumChannels() >= 2)
        host.renderAudio (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples(), getSampleRate());
    else if (buffer.getNumChannels() == 1)
    {
        tmpR.resize ((size_t) buffer.getNumSamples());
        host.renderAudio (buffer.getWritePointer (0), tmpR.data(), buffer.getNumSamples(), getSampleRate());
    }
}

void Asr10Processor::getStateInformation (MemoryBlock& mb)
{
    XmlElement x ("ASR10STATE");
    x.setAttribute ("romFolder", Asr10Host::savedFolder().getFullPathName());
    // la sesion del DAW guarda la maquina entera (instrumentos en memoria, secuencias, efecto...)
    MemoryBlock proj; String msg;
    if (host.isRunning() && host.saveProject (proj, msg)) x.setAttribute ("machine", proj.toBase64Encoding());
    copyXmlToBinary (x, mb);
}

void Asr10Processor::setStateInformation (const void* d, int n)
{
    if (auto x = getXmlFromBinary (d, n))
    {
        const File f (x->getStringAttribute ("romFolder"));
        String msg;
        if (f.isDirectory() && ! host.roms().complete()) host.prepareFolder (f, msg);
        MemoryBlock proj;
        if (host.roms().complete() && proj.fromBase64Encoding (x->getStringAttribute ("machine"))) host.loadProject (proj, msg);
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
            setResizeLimits (1100, 400, 2400, 1100);
            setSize (1400, 560);
        }
        void resized() override { studio.setBounds (getLocalBounds()); }
    private:
        Asr10Studio studio;
    };
}

AudioProcessorEditor* Asr10Processor::createEditor() { return new Asr10Editor (*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new asr10::Asr10Processor(); }
