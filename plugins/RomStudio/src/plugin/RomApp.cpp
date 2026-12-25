// Las maquinas clasicas como programas sueltos. Es el mismo programa con distinto nombre: "M1 Studio.exe" abre la M1, "MPC60 Studio.exe" la MPC60...
// (tambien vale  "Maquinas Clasicas.exe" --maquina M1). Cada una guarda sus ajustes de audio y su memoria aparte.
#include <JuceHeader.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#include "RomProcessors.h"
#include "plugin/RomWaves.h"

namespace
{
int chosen()
{
    static const int machine = []
    {
        const auto args = juce::JUCEApplicationBase::getCommandLineParameterArray(); const int at = args.indexOf ("--maquina"); auto name = at >= 0 && at + 1 < args.size() ? args[at + 1] : juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFileNameWithoutExtension();
        name = name.toUpperCase().removeCharacters (" -_"); for (int i = 0; i < romwaves::kMachines; ++i) if (name.startsWith (juce::String (romwaves::kIds[i]).toUpperCase().removeCharacters (" -_"))) return i; return -1;
    }();
    return machine;
}
int picked = -1; int machine() { return picked >= 0 ? picked : juce::jmax (0, chosen()); }
juce::String title() { return juce::String (romwaves::kIds[machine()]) + " Studio"; }
struct App final : public juce::JUCEApplication
{
    juce::ApplicationProperties props; std::unique_ptr<juce::StandaloneFilterWindow> window; std::unique_ptr<juce::Component> menu;
    const juce::String getApplicationName() override { return title(); } const juce::String getApplicationVersion() override { return JucePlugin_VersionString; } bool moreThanOneInstanceAllowed() override { return true; }
    void open()
    {
        juce::PropertiesFile::Options o; o.applicationName = title(); o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support";
       #if JUCE_LINUX || JUCE_BSD
        o.folderName = "~/.config";
       #endif
        props.setStorageParameters (o);
        window = std::make_unique<juce::StandaloneFilterWindow> (title(), juce::Colour (0xff1b1d22), std::make_unique<juce::StandalonePluginHolder> (props.getUserSettings(), false)); window->setVisible (true);
        RomProcessor::devices() = [] () -> juce::AudioDeviceManager* { auto* h = juce::StandalonePluginHolder::getInstance(); return h ? &h->deviceManager : nullptr; };
        if (auto* h = juce::StandalonePluginHolder::getInstance()) for (const auto& d : juce::MidiInput::getAvailableDevices()) h->deviceManager.setMidiInputDeviceEnabled (d.identifier, true);
    }
    void initialise (const juce::String&) override
    {
        if (chosen() >= 0) { open(); return; }
        // sin nombre de maquina: se pregunta
        struct Pick final : public juce::DocumentWindow { Pick() : DocumentWindow ("Maquinas clasicas", juce::Colour (0xff1b1d22), closeButton) {} void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); } };
        auto w = std::make_unique<Pick>(); auto* c = new juce::Component(); for (int i = 0; i < romwaves::kMachines; ++i) { auto* b = new juce::TextButton (romwaves::kIds[i]); b->setBounds (12, 12 + i * 46, 296, 38); b->onClick = [this, i] { picked = i; juce::MessageManager::callAsync ([this] { menu.reset(); open(); }); }; buttons.add (b); c->addAndMakeVisible (b); }
        c->setSize (320, 12 + romwaves::kMachines * 46 + 4); w->setUsingNativeTitleBar (true); w->setContentOwned (c, true); w->centreWithSize (w->getWidth(), w->getHeight()); w->setVisible (true); menu = std::move (w);
    }
    juce::OwnedArray<juce::Button> buttons;
    void shutdown() override { RomProcessor::devices() = nullptr; menu.reset(); window.reset(); props.saveIfNeeded(); }
    void systemRequestedQuit() override { if (window) window->pluginHolder->savePluginState(); if (juce::ModalComponentManager::getInstance()->cancelAllModalComponents()) juce::Timer::callAfterDelay (100, [] { if (auto* a = juce::JUCEApplicationBase::getInstance()) a->systemRequestedQuit(); }); else quit(); }
};
}
juce::JUCEApplicationBase* juce_CreateApplication(); juce::JUCEApplicationBase* juce_CreateApplication() { return new App(); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(); juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return romwaves::make (machine()).release(); }
