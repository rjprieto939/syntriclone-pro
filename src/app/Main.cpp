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

        const auto mt = juce::SystemStats::getEnvironmentVariable ("XSTUDIO_MIDI_TEST", {});
        if (mt.isNotEmpty())
            juce::Timer::callAfterDelay (2500, [this, mt] { if (mainWindow != nullptr) mainWindow->content->runMidiTrackTest (juce::File (mt)); });

        auto arg = commandLine.unquoted().trim();
        if (arg.isNotEmpty() && juce::File::isAbsolutePath (arg) && juce::File (arg).existsAsFile())
            mainWindow->content->openAny (juce::File (arg));
    }

    void shutdown() override
    {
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
