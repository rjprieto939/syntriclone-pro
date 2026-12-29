#include "ui/ColourPanel.h"
#include "app/MainComponent.h"
#include "ui/ClassicLookAndFeel.h"
#include "app/Translations.h"
#include "core/PluginHost.h"

namespace syntri
{
class MainWindow : public juce::DocumentWindow
{
public:
    MainWindow (const juce::String& name, juce::ApplicationCommandManager& cm)
        : DocumentWindow (name, theme::background, DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        auto* mc = new MainComponent (cm);
        content = mc;
        mc->onTitleChanged = [this] (const juce::String& t) { setName (t); };
        setContentOwned (mc, true);
        setResizable (true, true);
        setResizeLimits (900, 600, 10000, 10000);
        centreWithSize (juce::jmin (1400, getParentMonitorArea().getWidth() - 80),
                        juce::jmin (900, getParentMonitorArea().getHeight() - 80));
        addKeyListener (cm.getKeyMappings());
        setVisible (true);
    }

    void closeButtonPressed() override
    {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }

    MainComponent* content = nullptr;
};

// Si la app se cae, deja un informe con la pila (con el .pdb junto al exe salen los nombres de funcion) en
// Documentos\XStudio-crash.txt y junto al exe, para poder arreglarlo con datos y no a ciegas.
// Prueba sin tarjeta de sonido (XSTUDIO_FAKE_AUDIO=1): un hilo llama al motor como lo haria el dispositivo
struct FakeAudioDevice : juce::AudioIODevice
{
    FakeAudioDevice() : AudioIODevice ("Fake", "Fake") {}
    juce::StringArray getOutputChannelNames() override { return { "L", "R" }; }
    juce::StringArray getInputChannelNames() override { return { "L", "R" }; }
    juce::Array<double> getAvailableSampleRates() override { return { 44100.0 }; }
    juce::Array<int> getAvailableBufferSizes() override { return { 512 }; }
    int getDefaultBufferSize() override { return 512; }
    juce::String open (const juce::BigInteger&, const juce::BigInteger&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (juce::AudioIODeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 512; }
    double getCurrentSampleRate() override { return 44100.0; }
    int getCurrentBitDepth() override { return 32; }
    juce::BigInteger getActiveOutputChannels() const override { return 3; }
    juce::BigInteger getActiveInputChannels() const override { return 3; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
};
struct FakeAudioThread : juce::Thread
{
    juce::AudioIODeviceCallback& cb;
    FakeAudioDevice dev;
    explicit FakeAudioThread (juce::AudioIODeviceCallback& c) : Thread ("fake audio"), cb (c) {}
    void run() override
    {
        cb.audioDeviceAboutToStart (&dev);
        juce::AudioBuffer<float> in (2, 512), out (2, 512);
        in.clear();
        while (! threadShouldExit())
        {
            cb.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, 512, {});
            wait (11);
        }
    }
};
static std::unique_ptr<FakeAudioThread> fakeAudio;

static void xstudioCrashHandler (void*)
{
    const auto text = "XStudio Suite " + juce::String (JUCE_APPLICATION_VERSION_STRING) + " se cerro por un error - "
                    + juce::Time::getCurrentTime().toString (true, true) + "\r\n\r\n" + juce::SystemStats::getStackBacktrace();
    juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("XStudio-crash.txt").replaceWithText (text);
    juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile ("XStudio-crash.txt").replaceWithText (text);
}

class SyntriCloneApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return true; }

    void initialise (const juce::String& commandLine) override
    {
        {
            juce::StringArray args;
            args.addTokens (commandLine, true);
            args.trim();
            for (auto& a : args) a = a.unquoted();
            if (args.size() > 0 && args[0] == PluginHost::scanArg)
            {
                // Proceso hijo del escaner de plugins: sin ventana, analiza un archivo y termina
                args.remove (0);
                // se escanea con el bucle de mensajes en marcha (algunos plugins comprueban su licencia
                // o necesitan COM / ventanas; sin bucle fallaban y pedian registrarse de nuevo)
                juce::MessageManager::callAsync ([args] {
                    juce::JUCEApplication::getInstance()->setApplicationReturnValue (PluginHost::runScanChild (args));
                    juce::JUCEApplication::quit();
                });
                return;
            }
        }
        juce::SystemStats::setApplicationCrashHandler (xstudioCrashHandler);
        installSpanishTranslations();
        ColourPanel::load();      // tema de colores elegido
        lnf.applyTheme();
        juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
        commandManager = std::make_unique<juce::ApplicationCommandManager>();
        mainWindow = std::make_unique<MainWindow> ("XStudio Suite", *commandManager);

        const auto snaps = juce::SystemStats::getEnvironmentVariable ("XSTUDIO_SNAPSHOTS", {});
        if (snaps.isNotEmpty())
            juce::Timer::callAfterDelay (2500, [this, snaps] { if (mainWindow != nullptr) mainWindow->content->runUiSnapshots (juce::File (snaps)); });

        const auto xt = juce::SystemStats::getEnvironmentVariable ("XSTUDIO_XTRAKER_TEST", {});
        if (xt.isNotEmpty())
            juce::Timer::callAfterDelay (2500, [this, xt] {
                if (mainWindow != nullptr)
                    mainWindow->content->runXtrakerTest (juce::File (xt.upToFirstOccurrenceOf (";", false, false)), juce::File (xt.fromFirstOccurrenceOf (";", false, false)));
            });

        if (juce::SystemStats::getEnvironmentVariable ("XSTUDIO_FAKE_AUDIO", {}).isNotEmpty())
        {
            fakeAudio = std::make_unique<FakeAudioThread> (mainWindow->content->audioEngineForTests());
            fakeAudio->startThread();
        }
        // XSTUDIO_ROOM_TEST=sala:captura.png  abre una sala (0 Crear ... 4 XS-10, 5 XS-12), espera y guarda una captura
        const auto rt = juce::SystemStats::getEnvironmentVariable ("XSTUDIO_ROOM_TEST", {});
        if (rt.isNotEmpty())
            juce::Timer::callAfterDelay (2500, [this, rt] {
                if (mainWindow == nullptr) return;
                mainWindow->content->openSection (rt.upToFirstOccurrenceOf (":", false, false).getIntValue());
                if (juce::SystemStats::getEnvironmentVariable ("XSTUDIO_MPK_TEST", {}).isNotEmpty())
                    juce::Timer::callAfterDelay (4000, [this] {
                        if (mainWindow == nullptr) return;
                        // como una MPK mini: perilla K1 abajo, K8 arriba y pad 1
                        mainWindow->content->injectMidiForTests (juce::MidiMessage::controllerEvent (1, 70, 5));
                        mainWindow->content->injectMidiForTests (juce::MidiMessage::controllerEvent (1, 77, 127));
                        mainWindow->content->injectMidiForTests (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100));
                    });
                juce::Timer::callAfterDelay (6000, [this, rt] {
                    if (mainWindow == nullptr) return;
                    auto* c = mainWindow->content;
                    auto img = c->createComponentSnapshot (c->getLocalBounds());
                    juce::File f (rt.fromFirstOccurrenceOf (":", false, false));
                    f.deleteFile();
                    juce::FileOutputStream os (f);
                    juce::PNGImageFormat().writeImageToStream (img, os);
                    std::fprintf (stderr, "ROOM_TEST ok\n");
                });
            });

        const auto mt = juce::SystemStats::getEnvironmentVariable ("XSTUDIO_MIDI_TEST", {});
        if (mt.isNotEmpty())
            juce::Timer::callAfterDelay (2500, [this, mt] { if (mainWindow != nullptr) mainWindow->content->runMidiTrackTest (juce::File (mt)); });

        auto arg = commandLine.unquoted().trim();
        if (arg.isNotEmpty() && juce::File::isAbsolutePath (arg) && juce::File (arg).existsAsFile())
            mainWindow->content->openAny (juce::File (arg));
    }

    void shutdown() override
    {
        if (fakeAudio != nullptr) fakeAudio->stopThread (2000);
        fakeAudio.reset();
        mainWindow = nullptr;
        commandManager = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        juce::LocalisedStrings::setCurrentMappings (nullptr);
    }

    void systemRequestedQuit() override
    {
        if (mainWindow != nullptr && mainWindow->content != nullptr)
            mainWindow->content->confirmDiscard ([] { juce::JUCEApplication::quit(); });
        else
            quit();
    }

    void anotherInstanceStarted (const juce::String&) override {}

private:
    ClassicLookAndFeel lnf;
    std::unique_ptr<juce::ApplicationCommandManager> commandManager;
    std::unique_ptr<MainWindow> mainWindow;
};
}

START_JUCE_APPLICATION (syntri::SyntriCloneApplication)
