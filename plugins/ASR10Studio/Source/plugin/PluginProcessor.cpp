#include "plugin/PluginProcessor.h"
#include "gui/Asr10Studio.h"

namespace asr10
{
using namespace juce;

Asr10Processor::Asr10Processor()
    : AudioProcessor (BusesProperties().withOutput ("Salida", AudioChannelSet::stereo(), true)
                                       .withOutput ("AUX 1", AudioChannelSet::stereo(), false)
                                       .withOutput ("AUX 2", AudioChannelSet::stereo(), false)
                                       .withOutput ("AUX 3", AudioChannelSet::stereo(), false)
                                       .withInput ("Entrada de sampleo", AudioChannelSet::stereo(), false))
{
    // EPROM y sistemas cargados con la maquina apagada: se enciende con POWER (o al abrir una sesion guardada)
    const auto f = Asr10Host::findRomFolder();
    if (f.isDirectory()) { String msg; host.prepareFolder (f, msg); }
    if (wrapperType == wrapperType_Standalone)
    {
        standaloneMidi = std::make_unique<StandaloneMidi> (host);
        auto* sm = standaloneMidi.get();
        host.midiDeviceNames = [sm] { return sm->names; };
        host.midiDeviceOn = [sm] (const String& n) { return sm->isOn (n); };
        host.setMidiDeviceOn = [sm] (const String& n, bool on) { sm->setOn (n, on); };
        host.reconnectMidi = [sm] { for (auto& d : sm->open) d->stop(); sm->open.clear(); sm->openIds.clear(); sm->timerCallback(); };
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

bool Asr10Processor::StandaloneMidi::defaultOn (const String& name)
{
    // por defecto solo controladores reales: los puertos virtuales o de red (Akai Network - DAW Control,
    // loopMIDI, MIDIIN2...) traen datos de otros programas que se mezclan con el teclado y atascan el MIDI IN
    const auto n = name.toLowerCase();
    for (auto* v : { "network", "daw control", "loopmidi", "virtual", "microsoft gs", "midiin2", "rtpmidi", "session", "loopbe", "iac" })
        if (n.contains (v)) return false;
    return true;
}

bool Asr10Processor::StandaloneMidi::isOn (const String& name) const
{
    if (userOn.contains (name)) return true;
    if (userOff.contains (name)) return false;
    return defaultOn (name);
}

void Asr10Processor::StandaloneMidi::setOn (const String& name, bool on)
{
    userOn.removeString (name); userOff.removeString (name);
    (on ? userOn : userOff).add (name);
    XmlElement xml ("ASR10STUDIO");
    if (auto x = parseXML (Asr10Host::settingsFile())) xml = *x;
    xml.setAttribute ("midiOn", userOn.joinIntoString ("\n"));
    xml.setAttribute ("midiOff", userOff.joinIntoString ("\n"));
    Asr10Host::settingsFile().getParentDirectory().createDirectory();
    xml.writeTo (Asr10Host::settingsFile());
    timerCallback();
}

void Asr10Processor::StandaloneMidi::loadChoices()
{
    if (auto x = parseXML (Asr10Host::settingsFile()))
    {
        userOn = StringArray::fromLines (x->getStringAttribute ("midiOn")); userOn.removeEmptyStrings();
        userOff = StringArray::fromLines (x->getStringAttribute ("midiOff")); userOff.removeEmptyStrings();
    }
}

void Asr10Processor::StandaloneMidi::timerCallback()
{
    const auto devs = MidiInput::getAvailableDevices();
    names.clear();
    String ids;
    for (auto& d : devs) { names.add (d.name); ids << d.identifier << "|"; }
    if (ids != lastIds)
    {
        // en Windows un puerto que se desenchufa y vuelve entre dos vueltas queda abierto pero muerto
        for (auto& d : open) d->stop();
        open.clear(); openIds.clear();
        lastIds = ids;
    }
    // los que se desconectaron o se desactivaron se cierran (al volver a enchufarlos se abren otra vez)
    for (int i = (int) open.size(); --i >= 0;)
    {
        bool keep = false;
        for (auto& d : devs) keep = keep || (d.identifier == openIds[i] && isOn (d.name));
        if (! keep) { open[(size_t) i]->stop(); open.erase (open.begin() + i); openIds.remove (i); }
    }
    for (auto& d : devs)
    {
        if (openIds.contains (d.identifier) || ! isOn (d.name)) continue;
        if (auto in = MidiInput::openDevice (d.identifier, this))
        {
            in->start();
            open.push_back (std::move (in));
            openIds.add (d.identifier);
            failedIds.removeString (d.identifier);
        }
        else failedIds.addIfNotAlreadyThere (d.identifier);   // en Windows: lo tiene abierto otro programa
    }
    StringArray info;
    for (auto& d : devs)
        if (isOn (d.name))
            info.add (d.name + (openIds.contains (d.identifier) ? String (CharPointer_UTF8 (" \xe2\x9c\x93")) : String (" (ocupado por otro programa)")));
    host.writeMidiLog (false);
    host.setMidiDevicesInfo (devs.isEmpty() ? String ("ningun controlador MIDI conectado")
                                            : info.isEmpty() ? String ("ningun controlador activado (boton Controlador MIDI)") : info.joinIntoString (", "));
}

Asr10Processor::~Asr10Processor() = default;

bool Asr10Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    // salida principal estereo y, opcionales, las tres salidas del expansor (AUX 1-3, estereo)
    if (l.getMainOutputChannelSet() != AudioChannelSet::stereo()) return false;
    for (int b = 1; b < l.outputBuses.size(); ++b)
        if (! l.outputBuses[b].isDisabled() && l.outputBuses[b] != AudioChannelSet::stereo()) return false;
    return l.getMainInputChannelSet().isDisabled() || l.getMainInputChannelSet() == AudioChannelSet::stereo();
}

void Asr10Processor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    // el MIDI del DAW entra por el MIDI IN real (DUART, a 31250 baudios): notas, controles, pitch bend,
    // cambios de programa y SysEx, en el canal que tenga configurado el XS-10; su MIDI OUT vuelve al DAW.
    // En el .exe tambien llegan aqui los controladores marcados en Options > Audio/MIDI Settings: se aceptan
    // siempre (en Windows, si el mismo puerto lo abren Options y el XS-10, solo uno de los dos recibe), y si
    // llegan por los dos caminos el host descarta la copia.
    for (const auto m : midi) host.midiFromHost (m.getMessage(), 0);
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
    // principal + AUX 1-3 activas en el DAW; las AUX desactivadas suenan por la principal
    float* outs[8] = {};
    auto mainBus = getBusBuffer (buffer, false, 0);
    tmpR.resize ((size_t) buffer.getNumSamples());
    outs[0] = mainBus.getNumChannels() > 0 ? mainBus.getWritePointer (0) : nullptr;
    outs[1] = mainBus.getNumChannels() > 1 ? mainBus.getWritePointer (1) : tmpR.data();
    int numOuts = 2;
    for (int a = 0; a < 3; ++a)
        if (a + 1 < getBusCount (false) && getBus (false, a + 1) != nullptr && getBus (false, a + 1)->isEnabled())
        {
            auto bb = getBusBuffer (buffer, false, a + 1);
            if (bb.getNumChannels() >= 2) { outs[2 + a * 2] = bb.getWritePointer (0); outs[3 + a * 2] = bb.getWritePointer (1); numOuts = 4 + a * 2; }
        }
    if (outs[0] != nullptr) host.renderAudioMulti (outs, numOuts, buffer.getNumSamples(), getSampleRate());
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
