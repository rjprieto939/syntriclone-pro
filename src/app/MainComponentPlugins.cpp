// Host VST3/VST2: racks por pista y de la vista de onda, MIDI en vivo (Hito 5)
#include "app/MainComponent.h"
#include "app/CommandIDs.h"

namespace syntri
{
using namespace juce;

void MainComponent::initPlugins()
{
    pluginHost = std::make_unique<PluginHost> (*props->getUserSettings());
    waveRack = std::make_unique<PluginRack> (*pluginHost, "Vista de onda");

    // MIDI en vivo: todas las entradas MIDI van al rack seleccionado (instrumentos VSTi)
    auto& dm = engine.getDeviceManager();
    for (auto& d : MidiInput::getAvailableDevices())
        dm.setMidiInputDeviceEnabled (d.identifier, true);
    dm.addMidiInputDeviceCallback ({}, &pluginHost->midi);
    dm.addMidiInputDeviceCallback ({}, &sequencer.getMidiCollector());
    sequencer.setControllerMap (seq::ControllerMap::fromString (props->getUserSettings()->getValue ("controllerMap", seq::ControllerMap::mpkMini().toString())));
    devicePrepared();
    updateMidiTarget();
}

void MainComponent::shutdownPlugins()
{
    if (pluginHost == nullptr)
        return;
    engine.outputInsert = nullptr;
    engine.getDeviceManager().removeMidiInputDeviceCallback ({}, &pluginHost->midi);
    engine.getDeviceManager().removeMidiInputDeviceCallback ({}, &sequencer.getMidiCollector());
    pluginHost->midiTarget = nullptr;
    session.clearInsertProcessors();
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
    waveRack->prepare (rate, block);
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
        if (isPositiveAndBelow (session.selectedTrack, (int) tracks.size()))
            if (auto it = trackRacks.find (tracks[(size_t) session.selectedTrack].uid); it != trackRacks.end())
                target = it->second.get();
    }
    else
        target = waveRack.get();
    pluginHost->midiTarget = target;
}

void MainComponent::launchWindow (Component* content, const String& title)
{
    DialogWindow::LaunchOptions o;
    o.content.setOwned (content);
    o.dialogTitle = title;
    o.dialogBackgroundColour = theme::background;
    o.componentToCentreAround = this;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.launchAsync();
}

// ============================================================================
void MainComponent::openTrackRack (int trackIndex)
{
    const auto& tracks = session.getState().tracks;
    if (! isPositiveAndBelow (trackIndex, (int) tracks.size()))
        return;
    const int uid = tracks[(size_t) trackIndex].uid;
    auto& rack = trackRacks[uid];
    if (rack == nullptr)
    {
        rack = std::make_shared<PluginRack> (*pluginHost, tracks[(size_t) trackIndex].name);
        rack->prepare (session.getSampleRate(), jmax (256, preparedBlock));
        session.setInsertProcessor (uid, rack);
    }
    session.selectedTrack = trackIndex;
    updateMidiTarget();

    auto* comp = new PluginRackComponent (*rack, *pluginHost);
    comp->onRackChanged = [this] { syncRackStates(); };
    launchWindow (comp, "Rack de efectos - " + tracks[(size_t) trackIndex].name);
}

void MainComponent::openWaveRack()
{
    auto* comp = new PluginRackComponent (*waveRack, *pluginHost);
    comp->onApplyToSelection = [this] { applyWaveRack(); };
    comp->onMonitorChanged = [this] (bool on) {
        waveMonitor = on;
        engine.outputInsert = (! multitrackMode && waveMonitor) ? waveRack.get() : nullptr;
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
    for (auto& [uid, rack] : trackRacks)
        states[uid] = rack->toString();
    bool differs = false;
    for (auto& t : session.getState().tracks)
        if (auto it = states.find (t.uid); it != states.end() && it->second != t.pluginState)
            differs = true;
    if (differs)
        session.modifyLive ([states] (SessionState& s) {
            for (auto& t : s.tracks)
                if (auto it = states.find (t.uid); it != states.end())
                    t.pluginState = it->second;
        });
}

void MainComponent::reconcileRacks()
{
    if (pluginHost == nullptr)
        return;
    StringArray errors;
    for (auto& t : session.getState().tracks)
    {
        if (t.pluginState.isEmpty() || trackRacks.count (t.uid) > 0)
            continue;
        auto rack = std::make_shared<PluginRack> (*pluginHost, t.name);
        rack->prepare (session.getSampleRate(), jmax (256, preparedBlock));
        rack->fromString (t.pluginState, errors);
        trackRacks[t.uid] = rack;
        session.setInsertProcessor (t.uid, rack);
    }
    if (! errors.isEmpty())
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Plugins",
                                          "Algunos plugins no se pudieron cargar:\n" + errors.joinIntoString ("\n"), {}, this);
}
}
