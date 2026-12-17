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
    if (wrapperType == wrapperType_Standalone)
    {
        standaloneMidi = std::make_unique<StandaloneMidi> (host);
       #if JUCE_WINDOWS
        // primera vez que se abre el .exe (zip o portable): acceso directo en el escritorio. Solo una vez,
        // para respetar que el usuario lo borre
        auto x = parseXML (Asr10Host::settingsFile());
        XmlElement xml ("ASR10STUDIO");
        if (x != nullptr) xml = *x;
        if (! xml.getBoolAttribute ("desktopIcon"))
        {
            const auto desk = File::getSpecialLocation (File::userDesktopDirectory);
            if (desk.findChildFiles (File::findFiles, false, "XS-10*.lnk").isEmpty())
                File::getSpecialLocation (File::currentExecutableFile).createShortcut ("XS-10 (ASR10-Studio)", desk.getChildFile ("XS-10 (ASR10-Studio).lnk"));
            xml.setAttribute ("desktopIcon", true);
            Asr10Host::settingsFile().getParentDirectory().createDirectory();
            xml.writeTo (Asr10Host::settingsFile());
        }
       #endif
    }
}

void Asr10Processor::StandaloneMidi::timerCallback()
{
    const auto devs = MidiInput::getAvailableDevices();
    // los que se desconectaron se cierran (al volver a enchufarlos se abren otra vez)
    for (int i = (int) open.size(); --i >= 0;)
    {
        bool still = false;
        for (auto& d : devs) still = still || d.identifier == openIds[i];
        if (! still) { open[(size_t) i]->stop(); open.erase (open.begin() + i); openIds.remove (i); }
    }
    for (auto& d : devs)
    {
        if (openIds.contains (d.identifier)) continue;
        if (auto in = MidiInput::openDevice (d.identifier, this))
        {
            in->start();
            open.push_back (std::move (in));
            openIds.add (d.identifier);
            failedIds.removeString (d.identifier);
        }
        else failedIds.addIfNotAlreadyThere (d.identifier);   // en Windows: lo tiene abierto otro programa (o Opciones)
    }
    StringArray info;
    for (auto& d : devs)
        info.add (d.name + (openIds.contains (d.identifier) ? String (CharPointer_UTF8 (" \xe2\x9c\x93")) : String (" (ocupado)")));
    openCount = (int) open.size();
    busyCount = failedIds.size();
    host.setMidiDevicesInfo (devs.isEmpty() ? String ("ningun controlador MIDI conectado") : info.joinIntoString (", "));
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
    // en el .exe las entradas MIDI las abre StandaloneMidi (si ademas se marcan en Opciones no se duplican)
    // en Windows un puerto MIDI solo lo abre un programa: si el usuario lo marco en Opciones, lo abre JUCE
    // y llega por aqui; los que abre StandaloneMidi no pueden llegar dos veces
    if (standaloneMidi == nullptr || standaloneMidi->busyCount.load() > 0 || standaloneMidi->openCount.load() == 0)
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
