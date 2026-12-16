#include "ui/ToolWindow.h"
// Host VST3/VST2: racks por pista y de la vista de onda, MIDI en vivo (Hito 5)
#include "app/MainComponent.h"
#include "app/CommandIDs.h"

namespace syntri
{
using namespace juce;

void MainComponent::initPlugins()
{
    pluginHost = std::make_unique<PluginHost> (*props->getUserSettings());
    pluginHost->enableOutOfProcessScanning (File::getSpecialLocation (File::currentExecutableFile));
    {
        const auto crash = pluginHost->checkPreviousCrash();
        if (crash.isNotEmpty())
            Timer::callAfterDelay (1500, [this, crash] {
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Plugin desactivado", crash, {}, this);
            });
    }
    waveRack = std::make_unique<PluginRack> (*pluginHost, "Vista de onda");

    // MIDI en vivo: todas las entradas MIDI van al rack seleccionado (instrumentos VSTi)
    auto& dm = engine.getDeviceManager();
    // Primera ejecucion: se activan todas las entradas MIDI; despues se respeta lo elegido en Configuracion
    if (firstAudioRun)
        for (auto& d : MidiInput::getAvailableDevices())
            dm.setMidiInputDeviceEnabled (d.identifier, true);
    dm.addMidiInputDeviceCallback ({}, &pluginHost->midi);
    dm.addMidiInputDeviceCallback ({}, &sequencer.getMidiCollector());
    dm.addMidiInputDeviceCallback ({}, &asrMidi);   // con la sala XS-10 abierta el teclado MIDI entra por su MIDI IN
    sequencer.setControllerMap (seq::ControllerMap::fromString (props->getUserSettings()->getValue ("controllerMap", seq::ControllerMap::mpkMini().toString())));
    devicePrepared();
    updateMidiTarget();
    applyAudioOptions();
}

void MainComponent::shutdownPlugins()
{
    if (pluginHost == nullptr)
        return;
    if (mixerWindow != nullptr)
        delete mixerWindow.getComponent();
    engine.outputInsert = nullptr;
    engine.getDeviceManager().removeMidiInputDeviceCallback ({}, &pluginHost->midi);
    engine.getDeviceManager().removeMidiInputDeviceCallback ({}, &sequencer.getMidiCollector());
    engine.getDeviceManager().removeMidiInputDeviceCallback ({}, &asrMidi);
    pluginHost->midiTarget = nullptr;
    session.clearInsertProcessors();
    ToolWindow::closeAll();
        trackRacks.clear();
    waveRack.reset();
    pluginHost->saveList();
    pluginHost.reset();
}

void MainComponent::devicePrepared()
{
    auto* dev = engine.getDeviceManager().getCurrentAudioDevice();
    const double rate = dev != nullptr ? dev->getCurrentSampleRate() : 44100.0;
    const int block = jmax (256, dev != nullptr ? dev->getCurrentBufferSizeSamples() : 512);
    if (std::abs (rate - preparedRate) < 0.5 && block == preparedBlock)
        return;
    preparedRate = rate;
    preparedBlock = block;
    if (pluginHost == nullptr)
        return;
    pluginHost->midi.reset (rate);
    sequencer.prepare (rate, block);
    for (auto& r : channelFxRacks) if (r != nullptr) r->prepare (rate, block);
    waveRack->prepare (rate, block);
    waveOut.prepare (rate, block);
    session.prepareInserts (session.getSampleRate(), block);
}

void MainComponent::updateMidiTarget()
{
    if (pluginHost == nullptr)
        return;
    PluginRack* target = nullptr;
    if (multitrackMode)
    {
        const auto& tracks = session.getState().tracks;
        // el controlador toca la pista seleccionada; si esa no es MIDI, la pista MIDI armada
        int ti = session.selectedTrack;
        if (! (isPositiveAndBelow (ti, (int) tracks.size()) && tracks[(size_t) ti].midi) && armedMidiTrack() >= 0)
            ti = armedMidiTrack();
        if (isPositiveAndBelow (ti, (int) tracks.size()))
            if (auto it = trackRacks.find (tracks[(size_t) ti].uid); it != trackRacks.end())
                target = it->second.get();
    }
    else
        target = waveRack.get();
    pluginHost->midiTarget = target;
}

void MainComponent::launchWindow (Component* content, const String& title)
{
    // no modal: los editores de los plugins del rack deben poder usarse a la vez
    ToolWindow::show (title, content, this);
}

// ============================================================================
PluginRack* MainComponent::rackForKey (int key, const String& name, bool create)
{
    if (pluginHost == nullptr)
        return nullptr;
    auto it = trackRacks.find (key);
    if (it != trackRacks.end() && it->second != nullptr)
        return it->second.get();
    if (! create)
        return nullptr;
    auto rack = std::make_shared<PluginRack> (*pluginHost, name);
    rack->prepare (session.getSampleRate(), jmax (256, preparedBlock));
    session.setInsertProcessor (key, rack);
    trackRacks[key] = rack;
    return rack.get();
}

void MainComponent::openRackKey (int key, const String& name)
{
    auto* rack = rackForKey (key, name, true);
    if (rack == nullptr)
        return;
    const auto& tracks = session.getState().tracks;
    for (int i = 0; i < (int) tracks.size(); ++i)
        if (tracks[(size_t) i].uid == key)
            session.selectedTrack = i;
    updateMidiTarget();
    auto* comp = new PluginRackComponent (*rack, *pluginHost);
    comp->onRackChanged = [this] { syncRackStates(); };
    launchWindow (comp, "Inserts - " + name);
}

void MainComponent::openTrackRack (int trackIndex)
{
    const auto& tracks = session.getState().tracks;
    if (isPositiveAndBelow (trackIndex, (int) tracks.size()))
        openRackKey (tracks[(size_t) trackIndex].uid, tracks[(size_t) trackIndex].name);
}

void MainComponent::openWaveRack()
{
    auto* comp = new PluginRackComponent (*waveRack, *pluginHost);
    comp->onApplyToSelection = [this] { applyWaveRack(); };
    comp->onMonitorChanged = [this] (bool on) {
        waveMonitor = on;
        updateWaveOutput();
    };
    comp->setMonitorState (waveMonitor);
    comp->onRackChanged = [this] { commands.commandStatusChanged(); };
    comp->resized();
    launchWindow (comp, "Rack VST de la vista de onda");
}

void MainComponent::applyWaveRack()
{
    if (doc.isEmpty() || waveRack == nullptr || waveRack->isEmpty())
        return;
    engine.stop();
    const auto range = doc.getWorkRange();
    const double sr = doc.getSampleRate();
    // El rack se bloquea durante el proceso: la reproduccion en vivo lo omite mientras tanto
    BackgroundTask::run ("Aplicar rack VST", doc.copyRange (range.getStart(), range.getLength()),
                         [this, sr] (AudioBuffer<float>& b, const ProgressFn& progress) { waveRack->processOffline (b, sr, progress); },
                         [this, range] (AudioBuffer<float>& b) { doc.replaceRange (range.getStart(), range.getLength(), b, "Rack VST"); },
                         this);
}

// ============================================================================
void MainComponent::syncRackStates()
{
    std::map<int, String> states;
    for (auto& [key, rack] : trackRacks)
        states[key] = rack->toString();
    auto get = [&states] (int key, const String& current) {
        auto it = states.find (key);
        return it != states.end() ? it->second : current;
    };
    const auto& st = session.getState();
    bool differs = get (Session::masterInsertKey, st.masterPluginState) != st.masterPluginState;
    for (auto& t : st.tracks)
        differs = differs || get (t.uid, t.pluginState) != t.pluginState;
    for (int b = 0; b < (int) st.buses.size(); ++b)
        differs = differs || get (Session::busInsertKey (b), st.buses[(size_t) b].pluginState) != st.buses[(size_t) b].pluginState;
    if (differs)
        session.modifyLive ([get] (SessionState& s) {
            for (auto& t : s.tracks)
                t.pluginState = get (t.uid, t.pluginState);
            for (int b = 0; b < (int) s.buses.size(); ++b)
                s.buses[(size_t) b].pluginState = get (Session::busInsertKey (b), s.buses[(size_t) b].pluginState);
            s.masterPluginState = get (Session::masterInsertKey, s.masterPluginState);
        });
}

void MainComponent::reconcileRacks()
{
    if (pluginHost == nullptr)
        return;
    StringArray errors;
    auto restore = [&] (int key, const String& name, const String& state) {
        if (state.isEmpty() || trackRacks.count (key) > 0)
            return;
        auto rack = std::make_shared<PluginRack> (*pluginHost, name);
        rack->prepare (session.getSampleRate(), jmax (256, preparedBlock));
        rack->fromString (state, errors);
        trackRacks[key] = rack;
        session.setInsertProcessor (key, rack);
    };
    const auto& st = session.getState();
    for (auto& t : st.tracks)
        restore (t.uid, t.name, t.pluginState);
    for (int b = 0; b < (int) st.buses.size(); ++b)
        restore (Session::busInsertKey (b), st.buses[(size_t) b].name, st.buses[(size_t) b].pluginState);
    restore (Session::masterInsertKey, "Maestro", st.masterPluginState);
    if (! errors.isEmpty())
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Plugins",
                                          "Algunos plugins no se pudieron cargar:\n" + errors.joinIntoString ("\n"), {}, this);
}
}
