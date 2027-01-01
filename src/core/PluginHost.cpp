#include "core/PluginHost.h"
#include "fx/NativeInstrumentPlugin.h"
#include "core/PluginPresets.h"
#include "ui/Theme.h"
#include "ui/InAppWindow.h"
#include "fx/NativeInserts.h"
#include "seq/PluginSafety.h"
#include "seq/PluginInstrument.h"

namespace syntri
{
using namespace juce;

// ============================================================================
// PluginHost
// ============================================================================
PluginHost::PluginHost (PropertiesFile& s) : settings (s)
{
   #if JUCE_PLUGINHOST_VST3
    formats.addFormat (std::make_unique<VST3PluginFormat>());
   #endif
   #if JUCE_PLUGINHOST_VST
    formats.addFormat (std::make_unique<VSTPluginFormat>());
   #endif
    deadMansPedal = s.getFile().getSiblingFile ("PluginsQueFallaron.txt");
    pluginsafety::setMarkerFile (s.getFile().getSiblingFile ("PluginEnUso.txt"));
    if (auto xml = settings.getXmlValue ("knownPlugins"))
        known.recreateFromXml (*xml);
    midi.reset (44100.0);
}

int PluginHost::scanTimeoutMs = 20000;

namespace
{
    /** Escaneo dentro de la aplicacion, en el hilo principal y protegido: si el plugin se cae al
        examinarlo, se desactiva y el escaneo sigue con el siguiente. */
    bool guardedScan (PluginHost& host, AudioPluginFormat& format, OwnedArray<PluginDescription>& result, const String& id)
    {
        struct Ctx { PluginHost* h; AudioPluginFormat* f; OwnedArray<PluginDescription>* r; const String* id; bool ok; } ctx { &host, &format, &result, &id, true };
        MessageManager::getInstance()->callFunctionOnMessageThread ([] (void* p) -> void* {
            auto* c = static_cast<Ctx*> (p);
            PluginDescription d;
            d.fileOrIdentifier = *c->id;
            d.name = File::createFileWithoutCheckingPath (*c->id).getFileNameWithoutExtension();
            d.pluginFormatName = c->f->getName();
            pluginsafety::Marker mk ("escanear", d);
            c->ok = pluginsafety::guarded ([c] { c->f->findAllTypesForFile (*c->r, *c->id); });
            if (! c->ok)
            {
                c->r->clear();
                c->h->disable (d, "fallo al escanearlo");
            }
            return nullptr;
        }, &ctx);
        return ctx.ok && ! result.isEmpty();
    }

    struct GuardedScanner : public KnownPluginList::CustomScanner
    {
        explicit GuardedScanner (PluginHost& h) : host (h) {}
        bool findPluginTypesFor (AudioPluginFormat& format, OwnedArray<PluginDescription>& result, const String& id) override
        {
            return guardedScan (host, format, result, id);
        }
        PluginHost& host;
    };

    struct ChildScanner : public KnownPluginList::CustomScanner
    {
        ChildScanner (PluginHost& h, File e) : host (h), exe (std::move (e)) {}
        bool findPluginTypesFor (AudioPluginFormat& format, OwnedArray<PluginDescription>& result, const String& id) override
        {
            if (PluginHost::scanInChildProcess (exe, format.getName(), id, result, PluginHost::scanTimeoutMs, [this] { return shouldExit(); }))
                return true;
            // El proceso aparte no pudo (plugin que espera una ventana de licencia, protecciones que no
            // aceptan otro proceso...): se prueba dentro de la aplicacion, como hacen otros DAW.
            if (shouldExit()) return false;
            return guardedScan (host, format, result, id);
        }
        PluginHost& host;
        File exe;
    };
}

int PluginHost::runScanChild (const StringArray& args)
{
    if (args.size() < 3) return 2;
    AudioPluginFormatManager fm;
   #if JUCE_PLUGINHOST_VST3
    fm.addFormat (std::make_unique<VST3PluginFormat>());
   #endif
   #if JUCE_PLUGINHOST_VST
    fm.addFormat (std::make_unique<VSTPluginFormat>());
   #endif
    for (auto* f : fm.getFormats())
    {
        if (f->getName() != args[0]) continue;
        OwnedArray<PluginDescription> found;
        f->findAllTypesForFile (found, args[1]);
        XmlElement root ("SCAN");
        for (auto* d : found)
            root.addChildElement (d->createXml().release());
        return root.writeTo (File (args[2])) ? (found.isEmpty() ? 1 : 0) : 3;
    }
    return 4;
}

bool PluginHost::scanInChildProcess (const File& exe, const String& formatName, const String& id,
                                     OwnedArray<PluginDescription>& result, int timeoutMs, std::function<bool()> shouldExit)
{
    auto out = File::createTempFile (".scscan.xml");
    ChildProcess child;
    StringArray cmd { exe.getFullPathName(), scanArg, formatName, id, out.getFullPathName() };
    if (! child.start (cmd, 0))
        return false;
    const auto start = Time::getMillisecondCounter();
    bool ok = false;
    for (;;)
    {
        if (child.waitForProcessToFinish (50)) { ok = true; break; }
        if ((int) (Time::getMillisecondCounter() - start) > timeoutMs || (shouldExit && shouldExit()))
        {
            child.kill(); // plugin colgado: se mata el proceso y se sigue con el siguiente
            break;
        }
    }
    bool any = false;
    if (ok)
        if (auto xml = parseXML (out))
            for (auto* e : xml->getChildIterator())
            {
                auto d = std::make_unique<PluginDescription>();
                if (d->loadFromXml (*e)) { result.add (d.release()); any = true; }
            }
    out.deleteFile();
    return ok && any;
}

void PluginHost::enableOutOfProcessScanning (const File& exe)
{
    scannerExe = exe;
    applyScanMode();
}

bool PluginHost::isOutOfProcessScanning() const { return settings.getBoolValue ("scanOutOfProcess", false); }

void PluginHost::setOutOfProcessScanning (bool on)
{
    settings.setValue ("scanOutOfProcess", on);
    applyScanMode();
}

void PluginHost::applyScanMode()
{
    // Por defecto se escanea dentro de la aplicacion y en el hilo principal, como la mayoria de los DAW:
    // asi los sistemas de licencia (iLok, Native Access, Waves, Arturia, IK, AIR...) ven el mismo
    // proceso que luego carga el plugin. El escaneo rapido en procesos aparte es opcional.
    if (isOutOfProcessScanning() && scannerExe.existsAsFile())
        known.setCustomScanner (std::make_unique<ChildScanner> (*this, scannerExe));
    else
        known.setCustomScanner (std::make_unique<GuardedScanner> (*this));
}

static String disabledKey (const PluginDescription& d) { return d.pluginFormatName + "|" + d.fileOrIdentifier + "|" + d.name; }

bool PluginHost::isDisabled (const PluginDescription& d) const
{
    const auto list = StringArray::fromLines (settings.getValue ("disabledPlugins"));
    for (auto& l : list)
    {
        const auto parts = StringArray::fromTokens (l, "|", "");
        if (parts.size() >= 2 && parts[1] == d.fileOrIdentifier && (parts.size() < 3 || parts[2].isEmpty() || parts[2] == d.name
                                                                    || parts[2] == File::createFileWithoutCheckingPath (d.fileOrIdentifier).getFileNameWithoutExtension()))
            return true;
    }
    return false;
}

void PluginHost::disable (const PluginDescription& d, const String& reason)
{
    auto list = StringArray::fromLines (settings.getValue ("disabledPlugins"));
    list.removeEmptyStrings();
    if (! isDisabled (d)) list.add (disabledKey (d) + "|" + reason);
    settings.setValue ("disabledPlugins", list.joinIntoString ("\n"));
    // se quita de la lista de plugins y no se vuelve a escanear hasta reactivarlo
    for (auto& t : known.getTypes())
        if (t.fileOrIdentifier == d.fileOrIdentifier && (t.name == d.name || d.name == File::createFileWithoutCheckingPath (d.fileOrIdentifier).getFileNameWithoutExtension()))
            known.removeType (t);
    known.addToBlacklist (d.fileOrIdentifier);
    settings.saveIfNeeded();
}

StringArray PluginHost::getDisabledNames() const
{
    StringArray out;
    for (auto& l : StringArray::fromLines (settings.getValue ("disabledPlugins")))
    {
        const auto parts = StringArray::fromTokens (l, "|", "");
        if (parts.size() >= 3) out.add (parts[2] + (parts.size() >= 4 ? " (" + parts[3] + ")" : String()));
    }
    return out;
}

void PluginHost::enableAllDisabled()
{
    for (auto& l : StringArray::fromLines (settings.getValue ("disabledPlugins")))
    {
        const auto parts = StringArray::fromTokens (l, "|", "");
        if (parts.size() >= 2) known.removeFromBlacklist (parts[1]);
    }
    settings.setValue ("disabledPlugins", String());
    settings.saveIfNeeded();
}

String PluginHost::checkPreviousCrash()
{
    const auto s = pluginsafety::takeLastCrash();
    if (s.isEmpty()) return {};
    const auto parts = StringArray::fromTokens (s, "|", "");
    if (parts.size() < 3) return {};
    PluginDescription d;
    d.name = parts[1];
    d.fileOrIdentifier = parts[2];
    d.pluginFormatName = parts.size() > 3 ? parts[3] : String ("VST3");
    disable (d, "cerro la aplicacion al " + parts[0]);
    return "La ultima vez la aplicacion se cerro al " + parts[0] + " el plugin \"" + d.name + "\".\n\n"
           "Se desactivo para que no vuelva a pasar. Puedes reactivarlo en el Gestor de plugins (boton \"Reactivar desactivados\").";
}

StringArray PluginHost::takeRuntimeFaults()
{
    const SpinLock::ScopedLockType l (seq::PluginInstrument::faultLock());
    auto out = seq::PluginInstrument::faultLog();
    seq::PluginInstrument::faultLog().clear();
    return out;
}

PluginHost::~PluginHost()
{
    saveList();
}

void PluginHost::saveList()
{
    if (auto xml = known.createXml())
        settings.setValue ("knownPlugins", xml.get());
    settings.saveIfNeeded();
}

StringArray PluginHost::getFormatNames() const
{
    StringArray s;
    for (auto* f : formats.getFormats())
        s.add (f->getName());
    return s;
}

std::unique_ptr<AudioPluginInstance> PluginHost::create (const PluginDescription& d, double sr, int block, String& error)
{
    if (d.pluginFormatName == fx::nativeFormatName)
    {
        if (d.fileOrIdentifier.startsWith (fx::nativeInstrumentPrefix))
        {
            auto inst = fx::createNativeInstrument (d);
            if (inst == nullptr) error = "Instrumento nativo desconocido: " + d.fileOrIdentifier;
            return inst;
        }
        auto p = fx::createNativeInsert (d);
        if (p == nullptr) error = "Insert nativo desconocido: " + d.fileOrIdentifier;
        return p;
    }
    if (isDisabled (d))
    {
        error = "Este plugin esta desactivado porque antes cerro la aplicacion. Reactivalo en el Gestor de plugins si quieres probarlo otra vez.";
        return nullptr;
    }
    std::unique_ptr<AudioPluginInstance> p;
    pluginsafety::Marker mk ("cargar", d);
    if (! pluginsafety::guarded ([&] { p = formats.createPluginInstance (d, sr, block, error); }))
    {
        p.release();   // estado desconocido tras el fallo: no se toca
        disable (d, "fallo al cargarlo");
        error = "El plugin fallo al cargarse y se desactivo para proteger la aplicacion.";
        return nullptr;
    }
    return p;
}

void PluginHost::showScanner (Component* centreAround)
{
    struct ScannerWindow : public Component
    {
        ScannerWindow (PluginHost& h)
            : host (h), list (h.formats, h.known, h.deadMansPedal, &h.settings, true)
        {
            // Varios plugins a la vez solo en el modo de procesos aparte; si no, en el hilo principal
            if (host.isOutOfProcessScanning())
                list.setNumberOfThreadsForScanning (jlimit (2, 8, SystemStats::getNumCpus()));
            addAndMakeVisible (list);
            addAndMakeVisible (fastScan);
            fastScan.setToggleState (host.isOutOfProcessScanning(), dontSendNotification);
            fastScan.setTooltip ("Escanea varios plugins a la vez, cada uno en un proceso aparte (mas rapido y un plugin colgado no atasca). "
                                 "Algunos plugins con licencia (iLok, Native Access, Waves...) pueden pedir registro en ese modo: dejalo apagado si pasa.");
            fastScan.onClick = [this] {
                host.setOutOfProcessScanning (fastScan.getToggleState());
                list.setNumberOfThreadsForScanning (fastScan.getToggleState() ? jlimit (2, 8, SystemStats::getNumCpus()) : 0);
            };
            addAndMakeVisible (reenable);
            reenable.setTooltip ("Plugins desactivados porque se cayeron: " + host.getDisabledNames().joinIntoString (", "));
            reenable.setEnabled (! host.getDisabledNames().isEmpty());
            reenable.onClick = [this] {
                const auto names = host.getDisabledNames();
                host.enableAllDisabled();
                reenable.setEnabled (false);
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Plugins",
                    "Reactivados: " + names.joinIntoString (", ") + ".\nVuelve a escanear para que aparezcan en la lista.", {}, this);
            };
            addAndMakeVisible (info);
            info.setText ("Usa \"Opciones...\" para elegir las carpetas y escanear plugins "
                          + host.getFormatNames().joinIntoString (" / ") + ". Por defecto se buscan en las carpetas estandar de Windows "
                          "(C:\\Program Files\\Common Files\\VST3). Los plugins se escanean dentro de la aplicacion (compatible con sus licencias). Opcional: escaneo rapido en procesos aparte.",
                          dontSendNotification);
            info.setFont (theme::uiFont (12.0f));
            info.setJustificationType (Justification::topLeft);
            setSize (760, 520);
        }
        ~ScannerWindow() override { host.saveList(); }
        void resized() override
        {
            auto r = getLocalBounds().reduced (8);
            info.setBounds (r.removeFromTop (40));
            auto row = r.removeFromTop (24);
            reenable.setBounds (row.removeFromRight (180));
            fastScan.setBounds (row);
            list.setBounds (r);
        }
        PluginHost& host;
        PluginListComponent list;
        Label info;
        ToggleButton fastScan { "Escaneo rapido en procesos aparte (opcional)" };
        TextButton reenable { "Reactivar desactivados" };
    };

    new InAppWindow ("Gestor de plugins (" + getFormatNames().joinIntoString (" / ") + ")", new ScannerWindow (*this), true, centreAround, true);
}

Array<File> PluginHost::machineFiles()
{
    // las que vienen con el programa y, si faltan ahi, las de la carpeta VST3 del sistema
    static const char* const names[] = { "ASR10-Studio", "XS-12 Turbo", "MPC3000 Studio", "MPC60 Studio", "M1 Studio", "TRITON Studio", "PLANET PHATT Studio", "PROTEUS Studio", "EMULATOR III Studio", "EMULATOR II Studio",
                                         "U-110 Studio", "XS-50", "DX100 Studio", "MPC HYBRID Studio", "XS-01", "XS-81", "TR-707 Studio", "HR-16 Studio", "Kingston 90s Workstation", "PolyMemory" };
    const auto app = File::getSpecialLocation (File::currentExecutableFile).getParentDirectory().getChildFile ("Plugins");
    const auto common = File::getSpecialLocation (File::globalApplicationsDirectory).getChildFile ("Common Files").getChildFile ("VST3"), home = File::getSpecialLocation (File::userHomeDirectory).getChildFile (".vst3");
    Array<File> out;
    for (auto* n : names)
        for (auto& d : { app, app.getChildFile (n), common, home })
            if (const auto f = d.getChildFile (String (n) + ".vst3"); f.exists()) { out.add (f); break; }
    return out;
}

PopupMenu PluginHost::machineMenu (std::function<void (const PluginDescription&)> onChosen)
{
    static const std::map<String, String> alias { { "ASR10-Studio", "XS-10 (ASR-10)" }, { "XS-12 Turbo", "XS-12 Turbo (SP-12)" }, { "XS-50", "XS-50 (D-50)" }, { "XS-01", "XS-01 (CS01)" }, { "XS-81", "XS-81 (DMX)" }, { "Kingston 90s Workstation", "KINGSTON 90s" } };
    PopupMenu m;
    for (auto& f : machineFiles())
    {
        const auto name = f.getFileNameWithoutExtension(); const auto it = alias.find (name);
        m.addItem (it != alias.end() ? it->second : name.replace (" Studio", ""), [this, f, onChosen] {
            for (auto& t : known.getTypes()) if (File::createFileWithoutCheckingPath (t.fileOrIdentifier) == f) { onChosen (t); return; }
            OwnedArray<PluginDescription> found;
            for (auto* format : formats.getFormats()) if (found.isEmpty() && format->fileMightContainThisPluginType (f.getFullPathName())) guardedScan (*this, *format, found, f.getFullPathName());
            if (found.isEmpty()) { AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Maquinas de estudio", "No se pudo abrir " + f.getFullPathName()); return; }
            known.addType (*found[0]); saveList(); onChosen (*found[0]);
        });
    }
    return m;
}

void PluginHost::showPluginMenu (std::function<void (const PluginDescription&)> onChosen)
{
    auto types = known.getTypes();
    std::sort (types.begin(), types.end(), [] (auto& a, auto& b) {
        return a.manufacturerName.compareIgnoreCase (b.manufacturerName) < 0
               || (a.manufacturerName.equalsIgnoreCase (b.manufacturerName) && a.name.compareIgnoreCase (b.name) < 0);
    });
    PopupMenu fx, inst;
    std::map<String, PopupMenu> fxBy, instBy;
    for (auto& t : types)
    {
        auto& m = t.isInstrument ? instBy[t.manufacturerName] : fxBy[t.manufacturerName];
        m.addItem (t.name + "  (" + t.pluginFormatName + ")", [onChosen, t] { onChosen (t); });
    }
    for (auto& [man, m] : fxBy) fx.addSubMenu (man.isNotEmpty() ? man : String ("(desconocido)"), m);
    for (auto& [man, m] : instBy) inst.addSubMenu (man.isNotEmpty() ? man : String ("(desconocido)"), m);
    PopupMenu root, native;
    if (auto machines = machineMenu (onChosen); machines.getNumItems() > 0) { root.addSubMenu ("Maquinas de estudio (VST3)", machines); root.addSeparator(); }
    for (auto& d : fx::nativeInsertDescriptions())
        native.addItem (d.name + "  [" + d.category + "]", [onChosen, d] { onChosen (d); });
    root.addSubMenu ("Nativos de XStudio Suite (tiempo real)", native);
    PopupMenu nativeInst;
    for (auto& d : fx::nativeInstrumentDescriptions())
        nativeInst.addItem (d.name, [onChosen, d] { onChosen (d); });
    root.addSubMenu ("Instrumentos nativos de XStudio (sintes, pianos, cajas de ritmo)", nativeInst);
    root.addSeparator();
    root.addSubMenu ("Efectos VST", fx, ! fxBy.empty());
    root.addSubMenu ("Instrumentos VST", inst, ! instBy.empty());
    if (types.isEmpty())
        root.addItem ("(Escanea tus VST3 en Opciones > Gestor de plugins)", false, false, nullptr);
    root.showMenuAsync ({});
}

// ============================================================================
// PluginRack
// ============================================================================
namespace
{
    /** Envuelve el editor de un plugin con una barra de presets (vale para nativos y VST3). */
    class PresetBarWrapper : public Component, private ComponentListener
    {
    public:
        PresetBarWrapper (AudioPluginInstance& pl, AudioProcessorEditor* e) : plugin (pl), editor (e)
        {
            addAndMakeVisible (presetsBtn);
            addAndMakeVisible (saveBtn);
            addAndMakeVisible (current);
            addAndMakeVisible (editor.get());
            current.setColour (Label::textColourId, theme::text);
            current.setFont (theme::uiFont (12.0f, true));
            PluginDescription d;
            plugin.fillInPluginDescription (d);
            nativeId = d.fileOrIdentifier.startsWith ("native:") ? d.fileOrIdentifier.fromFirstOccurrenceOf ("native:", false, false) : String();
            presetsBtn.onClick = [this] { showMenu(); };
            saveBtn.setTooltip ("Guarda el ajuste actual como preset propio");
            saveBtn.onClick = [this] {
                auto* w = new InAppAlert ("Guardar preset de " + plugin.getName(), "Nombre del preset:", MessageBoxIconType::NoIcon);
                w->addTextEditor ("name", lastName.isNotEmpty() ? lastName : String ("Mi preset"));
                w->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
                w->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
                w->enterModalState (true, ModalCallbackFunction::create ([this, w] (int r) {
                    const auto n = w->getTextEditorContents ("name").trim();
                    if (r == 1 && n.isNotEmpty() && PluginPresets::save (plugin, n)) { lastName = n; current.setText ("Preset: " + n, dontSendNotification); }
                }), true);
            };
            editor->addComponentListener (this);
            setSize (jmax (420, editor->getWidth()), editor->getHeight() + barH);
        }
        ~PresetBarWrapper() override { if (editor != nullptr) editor->removeComponentListener (this); }
        void paint (Graphics& g) override { g.fillAll (theme::panel); }
        void resized() override
        {
            auto r = getLocalBounds();
            auto bar = r.removeFromTop (barH).reduced (4, 3);
            presetsBtn.setBounds (bar.removeFromLeft (110)); bar.removeFromLeft (4);
            saveBtn.setBounds (bar.removeFromLeft (130)); bar.removeFromLeft (8);
            current.setBounds (bar);
            if (editor != nullptr && ! resizingFromEditor) editor->setBounds (r.withWidth (jmax (r.getWidth(), editor->getWidth())));
        }

    private:
        AudioPluginInstance& plugin;
        std::unique_ptr<AudioProcessorEditor> editor;
        TextButton presetsBtn { "Presets" }, saveBtn { "Guardar preset..." };
        Label current;
        String nativeId, lastName;
        static constexpr int barH = 30;
        bool resizingFromEditor = false;

        void componentMovedOrResized (Component& c, bool, bool wasResized) override
        {
            if (&c != editor.get() || ! wasResized) return;
            const ScopedValueSetter<bool> svs (resizingFromEditor, true);
            setSize (jmax (420, editor->getWidth()), editor->getHeight() + barH);
            editor->setTopLeftPosition (0, barH);
        }
        void showMenu()
        {
            PopupMenu m;
            const auto ps = fx::insertPresets (nativeId);
            if (nativeId.isNotEmpty() && ! ps.empty())
            {
                m.addSectionHeader ("Presets de fabrica");
                for (auto& p : ps)
                    m.addItem (p.name, [this, p] { fx::applyInsertPreset (plugin, p); current.setText ("Preset: " + p.name, dontSendNotification); });
                m.addSeparator();
            }
            PluginPresets::addToMenu (m, plugin, this, [this] { current.setText ("Preset propio cargado / guardado", dontSendNotification); });
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (&presetsBtn));
        }
    };

    class PluginWindow : public InAppWindow
    {
    public:
        PluginWindow (AudioPluginInstance& p, const String& title)
            : InAppWindow (title, nullptr, true, nullptr, false)
        {
            AudioProcessorEditor* ed = nullptr;
            PluginDescription d;
            p.fillInPluginDescription (d);
            pluginsafety::Marker mk ("abrir la ventana de", d);
            if (! pluginsafety::guarded ([&] { ed = p.hasEditor() ? p.createEditorIfNeeded() : nullptr; }))
                ed = nullptr;
            if (ed == nullptr)
                ed = new GenericAudioProcessorEditor (p);
            // barra de presets encima del editor: de fabrica (nativos) y propios (guardar / cargar / borrar)
            setContent (new PresetBarWrapper (p, ed));
            if (auto* par = getParentComponent()) setCentrePosition (par->getLocalBounds().getCentre());
            setVisible (true);
            toFront (true);
        }
        void closeButtonPressed() override { setVisible (false); }
    };
}

PluginRack::PluginRack (PluginHost& h, String n) : host (h), name (std::move (n)) {}

PluginRack::~PluginRack()
{
    if (host.midiTarget.load() == this)
        host.midiTarget = nullptr;
    closeEditors();
    const ScopedLock sl (lock);
    slots.clear();
}

int PluginRack::size() const { const ScopedLock sl (lock); return (int) slots.size(); }
String PluginRack::getSlotName (int i) const { const ScopedLock sl (lock); return isPositiveAndBelow (i, (int) slots.size()) ? slots[(size_t) i]->plugin->getName() : String(); }
bool PluginRack::isBypassed (int i) const { const ScopedLock sl (lock); return isPositiveAndBelow (i, (int) slots.size()) && slots[(size_t) i]->bypass; }
bool PluginRack::isInstrument (int i) const { const ScopedLock sl (lock); return isPositiveAndBelow (i, (int) slots.size()) && slots[(size_t) i]->desc.isInstrument; }

void PluginRack::updateActive()
{
    int n = 0;
    for (auto& s : slots)
        if (! s->bypass)
            ++n;
    numActive = n;
}

void PluginRack::configureBuses (AudioPluginInstance& p)
{
    // Preferencia: estereo de entrada/salida (o solo salida estereo para instrumentos)
    auto layout = p.getBusesLayout();
    if (layout.inputBuses.size() > 0)
        layout.inputBuses.getReference (0) = AudioChannelSet::stereo();
    if (layout.outputBuses.size() > 0)
        layout.outputBuses.getReference (0) = AudioChannelSet::stereo();
    if (p.checkBusesLayoutSupported (layout))
        p.setBusesLayout (layout);
}

bool PluginRack::add (const PluginDescription& d, String& error)
{
    auto p = host.create (d, sampleRate, blockSize, error);
    if (p == nullptr)
        return false;
    {
        pluginsafety::Marker mk ("preparar", d);
        if (! pluginsafety::guarded ([&] {
                configureBuses (*p);
                p->setRateAndBufferSizeDetails (sampleRate, blockSize);
                p->prepareToPlay (sampleRate, blockSize);
            }))
        {
            p.release();
            host.disable (d, "fallo al prepararlo");
            error = "El plugin fallo al prepararse y se desactivo para proteger la aplicacion.";
            return false;
        }
    }
    auto slot = std::make_unique<Slot>();
    slot->desc = d;
    slot->plugin = std::move (p);
    {
        const ScopedLock sl (lock);
        slots.push_back (std::move (slot));
        updateActive();
    }
    sendChangeMessage();
    return true;
}

void PluginRack::remove (int i)
{
    std::unique_ptr<Slot> old;
    {
        const ScopedLock sl (lock);
        if (! isPositiveAndBelow (i, (int) slots.size()))
            return;
        old = std::move (slots[(size_t) i]);
        slots.erase (slots.begin() + i);
        updateActive();
    }
    old->window.reset();
    old->plugin->releaseResources();
    old.reset();
    sendChangeMessage();
}

void PluginRack::move (int i, int delta)
{
    {
        const ScopedLock sl (lock);
        const int j = i + delta;
        if (! isPositiveAndBelow (i, (int) slots.size()) || ! isPositiveAndBelow (j, (int) slots.size()))
            return;
        std::swap (slots[(size_t) i], slots[(size_t) j]);
    }
    sendChangeMessage();
}

AudioPluginInstance* PluginRack::getPlugin (int i) const
{
    const ScopedLock sl (lock);
    return isPositiveAndBelow (i, (int) slots.size()) ? slots[(size_t) i]->plugin.get() : nullptr;
}

String PluginRack::getSlotIdentifier (int i) const
{
    const ScopedLock sl (lock);
    return isPositiveAndBelow (i, (int) slots.size()) ? slots[(size_t) i]->desc.fileOrIdentifier : String();
}

void PluginRack::setBypassed (int i, bool b)
{
    {
        const ScopedLock sl (lock);
        if (! isPositiveAndBelow (i, (int) slots.size()))
            return;
        slots[(size_t) i]->bypass = b;
        updateActive();
    }
    sendChangeMessage();
}

void PluginRack::showEditor (int i)
{
    Slot* s = nullptr;
    {
        const ScopedLock sl (lock);
        if (isPositiveAndBelow (i, (int) slots.size()))
            s = slots[(size_t) i].get();
    }
    if (s == nullptr)
        return;
    if (s->window == nullptr)
        s->window = std::make_unique<PluginWindow> (*s->plugin, name + " - " + s->plugin->getName());
    s->window->setVisible (true);
    s->window->toFront (true);
}

void PluginRack::closeEditors()
{
    for (auto& s : slots)
        s->window.reset();
}

void PluginRack::prepare (double sr, int bs)
{
    const ScopedLock sl (lock);
    sampleRate = sr;
    blockSize = jmax (64, bs);
    work.setSize (8, blockSize);
    midiBuf.ensureSize (2048);
    liveBuf.ensureSize (2048);
    for (auto& s : slots)
    {
        if (s->faulted) continue;
        auto* pl = s->plugin.get();
        if (! pluginsafety::guarded ([&] {
                pl->releaseResources();
                pl->setRateAndBufferSizeDetails (sampleRate, blockSize);
                pl->prepareToPlay (sampleRate, blockSize);
            }))
            s->faulted = true;
    }
}

void PluginRack::processSlot (Slot& s, AudioBuffer<float>& io, int n, MidiBuffer& m)
{
    auto& p = *s.plugin;
    const int ins = p.getTotalNumInputChannels();
    const int outs = p.getTotalNumOutputChannels();
    const int chans = jmax (2, ins, outs);
    if (work.getNumChannels() < chans || work.getNumSamples() < n)
        work.setSize (chans, jmax (n, blockSize), false, false, true);

    AudioBuffer<float> buf (work.getArrayOfWritePointers(), chans, n);
    buf.clear();
    const bool instrument = ins == 0;
    if (! instrument)
    {
        if (ins == 1)
        {
            buf.copyFrom (0, 0, io, 0, 0, n);
            buf.addFrom (0, 0, io, 1, 0, n);
            buf.applyGain (0, 0, n, 0.5f);
        }
        else
            for (int ch = 0; ch < jmin (2, ins); ++ch)
                buf.copyFrom (ch, 0, io, ch, 0, n);
    }

    if (s.faulted.load()) return;   // plugin que fallo: queda puenteado
    if (! pluginsafety::guarded ([&] { p.processBlock (buf, m); }))
    {
        // fallo dentro del plugin: se puentea y se avisa, la aplicacion sigue funcionando
        if (! s.faulted.exchange (true))
        {
            const SpinLock::ScopedLockType l (seq::PluginInstrument::faultLock());
            seq::PluginInstrument::faultLog().add (s.desc.name);
        }
        return;
    }

    if (outs == 0)
        return;
    for (int ch = 0; ch < 2; ++ch)
    {
        const int src = jmin (ch, outs - 1);
        if (instrument)
            io.addFrom (ch, 0, buf, src, 0, n);
        else
            io.copyFrom (ch, 0, buf, src, 0, n);
    }
}

void PluginRack::setAutomatedParameter (int slot, int param, float v)
{
    const ScopedTryLock sl (lock);
    if (! sl.isLocked() || ! isPositiveAndBelow (slot, (int) slots.size()) || slots[(size_t) slot]->plugin == nullptr)
        return;
    const auto& params = slots[(size_t) slot]->plugin->getParameters();
    if (isPositiveAndBelow (param, params.size()))
        if (std::abs (params[param]->getValue() - v) > 1.0e-5f)
            params[param]->setValue (jlimit (0.0f, 1.0f, v));
}

int PluginRack::getNumParameters (int slot) const
{
    const ScopedLock sl (lock);
    return isPositiveAndBelow (slot, (int) slots.size()) && slots[(size_t) slot]->plugin != nullptr
               ? slots[(size_t) slot]->plugin->getParameters().size() : 0;
}

float PluginRack::getParameterValue (int slot, int param) const
{
    const ScopedLock sl (lock);
    if (! isPositiveAndBelow (slot, (int) slots.size()) || slots[(size_t) slot]->plugin == nullptr) return 0.0f;
    const auto& params = slots[(size_t) slot]->plugin->getParameters();
    return isPositiveAndBelow (param, params.size()) ? params[param]->getValue() : 0.0f;
}

String PluginRack::getParameterName (int slot, int param) const
{
    const ScopedLock sl (lock);
    if (! isPositiveAndBelow (slot, (int) slots.size()) || slots[(size_t) slot]->plugin == nullptr) return {};
    const auto& params = slots[(size_t) slot]->plugin->getParameters();
    return isPositiveAndBelow (param, params.size()) ? params[param]->getName (40) : String();
}

void PluginRack::process (AudioBuffer<float>& io, int numSamples)
{
    const ScopedTryLock sl (lock);
    if (! sl.isLocked() || io.getNumChannels() < 2)
        return;

    for (int pos = 0; pos < numSamples; pos += blockSize)
    {
        const int n = jmin (blockSize, numSamples - pos);
        AudioBuffer<float> sub (io.getArrayOfWritePointers(), 2, pos, n);
        midiBuf.clear();
        if (host.midiTarget.load() == this)
            host.midi.removeNextBlockOfMessages (midiBuf, n);
        for (auto& s : slots)
        {
            if (s->bypass)
                continue;
            MidiBuffer m (midiBuf);
            processSlot (*s, sub, n, m);
        }
    }
}

void PluginRack::processWithMidi (AudioBuffer<float>& io, int numSamples, const MidiBuffer& events)
{
    const ScopedTryLock sl (lock);
    if (! sl.isLocked() || io.getNumChannels() < 2)
        return;
    for (int pos = 0; pos < numSamples; pos += blockSize)
    {
        const int n = jmin (blockSize, numSamples - pos);
        AudioBuffer<float> sub (io.getArrayOfWritePointers(), 2, pos, n);
        midiBuf.clear();
        midiBuf.addEvents (events, pos, n, -pos);   // notas de los clips
        if (host.midiTarget.load() == this)
        {
            host.midi.removeNextBlockOfMessages (liveBuf, n);   // lo que se toca en vivo
            midiBuf.addEvents (liveBuf, 0, n, 0);
        }
        for (auto& s : slots)
        {
            if (s->bypass)
                continue;
            MidiBuffer m (midiBuf);
            processSlot (*s, sub, n, m);
        }
    }
}

bool PluginRack::hasInstrument() const
{
    const ScopedLock sl (lock);
    for (auto& s : slots)
        if (s->plugin != nullptr && s->plugin->getTotalNumInputChannels() == 0)
            return true;
    return false;
}

bool PluginRack::processOffline (AudioBuffer<float>& data, double sr, const std::function<bool (double)>& progress)
{
    const ScopedLock sl (lock);
    const double liveRate = sampleRate;
    const int liveBlock = blockSize;
    const int block = 2048;

    AudioBuffer<float> stereo (2, data.getNumSamples());
    for (int ch = 0; ch < 2; ++ch)
        stereo.copyFrom (ch, 0, data, jmin (ch, data.getNumChannels() - 1), 0, data.getNumSamples());

    int done = 0;
    const int activeCount = jmax (1, numActive.load());
    for (auto& s : slots)
    {
        if (s->bypass)
            continue;
        auto& p = *s->plugin;
        p.releaseResources();
        p.setNonRealtime (true);
        p.setRateAndBufferSizeDetails (sr, block);
        p.prepareToPlay (sr, block);
        const int latency = p.getLatencySamples();
        const int total = stereo.getNumSamples() + latency;
        AudioBuffer<float> out (2, total);
        out.clear();
        AudioBuffer<float> chunk (2, block);
        sampleRate = sr;
        blockSize = block;
        for (int pos = 0; pos < total; pos += block)
        {
            const int n = jmin (block, total - pos);
            chunk.clear();
            const int avail = jlimit (0, n, stereo.getNumSamples() - pos);
            for (int ch = 0; ch < 2; ++ch)
                if (avail > 0)
                    chunk.copyFrom (ch, 0, stereo, ch, pos, avail);
            MidiBuffer m;
            AudioBuffer<float> sub (chunk.getArrayOfWritePointers(), 2, n);
            processSlot (*s, sub, n, m);
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom (ch, pos, chunk, ch, 0, n);
            if (progress && (pos / block) % 32 == 0 && ! progress ((done + (double) pos / total) / activeCount))
            {
                p.setNonRealtime (false);
                prepare (liveRate, liveBlock);
                return false;
            }
        }
        // compensar la latencia del plugin
        for (int ch = 0; ch < 2; ++ch)
            stereo.copyFrom (ch, 0, out, ch, latency, stereo.getNumSamples());
        p.setNonRealtime (false);
        ++done;
    }

    data = adaptChannels (stereo, data.getNumChannels());
    prepare (liveRate, liveBlock); // CriticalSection es reentrante
    return true;
}

String PluginRack::toString() const
{
    const ScopedLock sl (lock);
    XmlElement root ("RACK");
    for (auto& s : slots)
    {
        auto* x = root.createNewChildElement ("SLOT");
        x->setAttribute ("bypass", s->bypass);
        x->addChildElement (s->desc.createXml().release());
        MemoryBlock state;
        s->plugin->getStateInformation (state);
        x->setAttribute ("state", state.toBase64Encoding());
    }
    return slots.empty() ? String() : root.toString (XmlElement::TextFormat().singleLine().withoutHeader());
}

void PluginRack::fromString (const String& text, StringArray& errors)
{
    auto root = parseXML (text);
    if (root == nullptr)
        return;
    for (auto* x : root->getChildWithTagNameIterator ("SLOT"))
    {
        PluginDescription d;
        if (auto* dx = x->getChildByName ("PLUGIN"); dx == nullptr || ! d.loadFromXml (*dx))
            continue;
        String err;
        if (! add (d, err))
        {
            errors.add (d.name + ": " + err);
            continue;
        }
        MemoryBlock state;
        if (state.fromBase64Encoding (x->getStringAttribute ("state")))
        {
            const ScopedLock sl (lock);
            slots.back()->plugin->setStateInformation (state.getData(), (int) state.getSize());
        }
        setBypassed (size() - 1, x->getBoolAttribute ("bypass"));
    }
}

// ============================================================================
// PluginRackComponent
// ============================================================================
PluginRackComponent::PluginRackComponent (PluginRack& r, PluginHost& h) : rack (r), host (h)
{
    addAndMakeVisible (addBtn);
    addAndMakeVisible (scanBtn);
    addChildComponent (applyBtn);
    addChildComponent (monitorBtn);
    addBtn.onClick = [this] {
        host.showPluginMenu ([this] (const PluginDescription& d) {
            String err;
            MouseCursor::showWaitCursor();
            const bool ok = rack.add (d, err);
            MouseCursor::hideWaitCursor();
            if (! ok)
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Plugin", "No se pudo cargar " + d.name + ":\n" + err, {}, this);
            else
                rack.showEditor (rack.size() - 1);
        });
    };
    scanBtn.onClick = [this] { host.showScanner (this); };
    applyBtn.onClick = [this] { if (onApplyToSelection) onApplyToSelection(); };
    monitorBtn.onClick = [this] { if (onMonitorChanged) onMonitorChanged (monitorBtn.getToggleState()); };
    rack.addChangeListener (this);
    rebuild();
    setSize (560, 360);
}

PluginRackComponent::~PluginRackComponent() { rack.removeChangeListener (this); }

void PluginRackComponent::setMonitorState (bool on)
{
    monitorBtn.setToggleState (on, dontSendNotification);
}

void PluginRackComponent::changeListenerCallback (ChangeBroadcaster*)
{
    rebuild();
    if (onRackChanged)
        onRackChanged();
}

void PluginRackComponent::rebuild()
{
    applyBtn.setVisible (onApplyToSelection != nullptr);
    monitorBtn.setVisible (onMonitorChanged != nullptr);
    rows.clear();
    for (int i = 0; i < rack.size(); ++i)
    {
        Row r;
        r.enabled = std::make_unique<ToggleButton>();
        r.enabled->setToggleState (! rack.isBypassed (i), dontSendNotification);
        r.enabled->setTooltip ("Activar / bypass");
        r.enabled->onClick = [this, i, b = r.enabled.get()] { rack.setBypassed (i, ! b->getToggleState()); };
        r.name = std::make_unique<Label> (String(), String (i + 1) + ". " + rack.getSlotName (i) + (rack.isInstrument (i) ? "  [instrumento]" : ""));
        r.name->setFont (theme::uiFont (13.0f, true));
        r.edit = std::make_unique<TextButton> ("Editar");
        r.edit->onClick = [this, i] { rack.showEditor (i); };
        r.up = std::make_unique<TextButton> ("Subir");
        r.up->onClick = [this, i] { rack.move (i, -1); };
        r.down = std::make_unique<TextButton> ("Bajar");
        r.down->onClick = [this, i] { rack.move (i, 1); };
        r.del = std::make_unique<TextButton> ("Quitar");
        r.del->onClick = [this, i] { rack.remove (i); };
        r.presets = std::make_unique<TextButton> ("Presets");
        const auto ident = rack.getSlotIdentifier (i).fromFirstOccurrenceOf ("native:", false, false);
        const auto ps = fx::insertPresets (ident);
        r.presets->onClick = [this, i, ps] {
            PopupMenu m;
            if (! ps.empty())
            {
                m.addSectionHeader ("Presets de fabrica");
                for (auto& p : ps)
                    m.addItem (p.name, [this, i, p] { if (auto* pl = rack.getPlugin (i)) fx::applyInsertPreset (*pl, p); });
                m.addSeparator();
            }
            if (auto* pl = rack.getPlugin (i))
                PluginPresets::addToMenu (m, *pl, this);
            m.showMenuAsync ({});
        };
        for (Component* c : { (Component*) r.enabled.get(), (Component*) r.name.get(), (Component*) r.edit.get(),
                              (Component*) r.up.get(), (Component*) r.down.get(), (Component*) r.del.get(), (Component*) r.presets.get() })
            addAndMakeVisible (c);
        rows.push_back (std::move (r));
    }
    resized();
    repaint();
}

void PluginRackComponent::paint (Graphics& g)
{
    g.fillAll (theme::background);
    auto r = getLocalBounds().reduced (8).withTrimmedTop (40).withTrimmedBottom (36);
    g.setColour (theme::lcdBg);
    g.fillRect (r);
    theme::drawBevel (g, r, true);
    if (rows.empty())
    {
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (13.0f));
        g.drawText ("Rack vacio. Pulsa \"Agregar plugin...\" (efectos o instrumentos VST3).", r, Justification::centred);
    }
}

void PluginRackComponent::resized()
{
    applyBtn.setVisible (onApplyToSelection != nullptr);
    monitorBtn.setVisible (onMonitorChanged != nullptr);
    auto r = getLocalBounds().reduced (8);
    auto top = r.removeFromTop (30);
    addBtn.setBounds (top.removeFromLeft (150));
    top.removeFromLeft (6);
    scanBtn.setBounds (top.removeFromLeft (150));
    auto bottom = r.removeFromBottom (28);
    applyBtn.setBounds (bottom.removeFromRight (180));
    monitorBtn.setBounds (bottom.removeFromLeft (240));
    r.removeFromTop (10);
    r.removeFromBottom (8);
    r = r.reduced (6);
    for (auto& row : rows)
    {
        auto line = r.removeFromTop (28).reduced (0, 2);
        row.enabled->setBounds (line.removeFromLeft (26));
        row.del->setBounds (line.removeFromRight (64));
        row.down->setBounds (line.removeFromRight (56));
        row.up->setBounds (line.removeFromRight (56));
        row.edit->setBounds (line.removeFromRight (64));
        row.presets->setBounds (line.removeFromRight (64));
        row.name->setBounds (line);
    }
}
}
