// Los riddims en las maquinas de muestreo de la suite que no son de RomStudio: XS-10 (ASR-10), XS-12 (SP-12 Turbo) y MPC3000
#include "app/MainComponent.h"
#include "app/MachineTabs.h"
#include "../../plugins/KingstonStudio/src/plugin/SamplerRiddims.h"
#include "../../plugins/KingstonStudio/src/plugin/RomWaves.h"
#include "../../plugins/KingstonStudio/src/plugin/Kits.h"

namespace syntri
{
using namespace juce;
struct MainComponent::RiddimJob : public ThreadWithProgressWindow
{
    std::function<bool (RiddimJob&)> work; std::function<void (bool)> done; String text;
    RiddimJob (const String& t, Component* c) : ThreadWithProgressWindow (t, true, true, 4000, "Cancelar", c) {}
    bool step (const String& s, double f) { setStatusMessage (s); setProgress (f); return ! threadShouldExit(); }
    bool good = false; void run() override { good = work (*this); }
    void threadComplete (bool cancelled) override { if (done) done (good && ! cancelled); }
};
void MainComponent::riddimMenu()
{
    const int m = visibleMachine(); if (m < 0 || m > 2 || (riddimJob != nullptr && riddimJob->isThreadRunning())) return;
    PopupMenu q; kits::addMenus (q, true, [this, m] (int k) { playSamplerRiddim (m, k, true); }); q.addSectionHeader ("Los riddims, en el secuenciador de esta maquina (ocupan su memoria: guarda antes tu proyecto)"); const auto n = romwaves::riddimNames();
    for (int i = 0; i < n.size(); ++i) { if (i > 0 && i % 22 == 0) q.addColumnBreak(); q.addItem (String (i + 1).paddedLeft ('0', 2) + "  " + n[i], [this, m, i] { studio().riddim[(size_t) m] = i; playSamplerRiddim (m, i); }); }
    q.showMenuAsync (PopupMenu::Options().withTargetComponent (machineTabs->riddims));
}
void MainComponent::playSamplerRiddim (int m, int index, bool kit)      // kit: index es un kit del usuario y solo van sus sonidos
{
    const auto names = kit ? kits::names() : romwaves::riddimNames(); if (! isPositiveAndBelow (index, names.size())) return; const String machine = m == 0 ? "XS-10" : m == 1 ? "XS-12" : "MPC3000";
    const auto say = [this, machine, kit] (const String& t, bool bad) { AlertWindow::showMessageBoxAsync (bad ? MessageBoxIconType::WarningIcon : MessageBoxIconType::InfoIcon, machine + (kit ? " - Kits" : " - Riddims"), t, {}, this); };
    riddimJob = std::make_shared<RiddimJob> (machine + (kit ? ": kit " : ": ") + names[index], this); auto& job = *riddimJob;
    if (m == 0)
    {
        if (asrHost == nullptr || ! asrHost->roms().complete()) { say ("Primero elige la carpeta con tus EPROM de la ASR-10.", true); return; } const File hi = asrHost->roms().hi, lo = asrHost->roms().lo, os = asrHost->systemDisk(); if (! os.existsAsFile()) { say ("No encuentro el disco del sistema 3.53.", true); return; }
        // los kits XStudio traen ya hecho su proyecto de la XS-10: se abre al momento. Si no vale para estas EPROM, se hace ahora
        if (kit) { const auto f = kits::folder().getChildFile ("XS-10").getChildFile (String (index + 1).paddedLeft ('0', 2) + " " + names[index] + ".xs10"); String msg; if (f.existsAsFile() && asrHost->loadProjectFile (f, msg)) { say ("Kit " + names[index] + ": bateria en la pista 1 (del Do2 hacia arriba, una tecla por pad); bajos, teclas, guitarra y sinte en las pistas siguientes; los loops, en la ultima.", false); return; } }
        auto state = std::make_shared<std::vector<uint8_t>>(); job.work = [=] (RiddimJob& j)
        {
            const auto rd = [] (const File& f) { MemoryBlock b; f.loadFileAsData (b); return std::vector<uint8_t> ((const uint8_t*) b.getData(), (const uint8_t*) b.getData() + b.getSize()); };
            if (kit) return romwaves::asrKit (index, rd (hi), rd (lo), rd (os), [&j] (const char* t, double f) { return j.step ("La ASR-10 samplea los sonidos del kit en sus pistas:\n" + String (CharPointer_UTF8 (t)), std::min (1.0, f * 2.6)); }, *state, j.text);
            return romwaves::asrRiddim (index, rd (hi), rd (lo), rd (os), [&j] (const char* t, double f) { return j.step ("La ASR-10 graba el riddim en su secuenciador (tarda un minuto):\n" + String (CharPointer_UTF8 (t)), f); }, *state, j.text);
        };
        job.done = [this, state, say] (bool good) { String msg; if (good) good = asrHost->openState (*state, msg); else msg = riddimJob->text; if (good) say (riddimJob->text, false); else if (msg.isNotEmpty() && ! msg.startsWith ("Cancelado")) say (msg, true); };
    }
    else if (m == 1)
    {
        auto mem = std::make_shared<std::vector<uint8_t>>(); auto rom = std::make_shared<std::vector<uint16_t>>(); if (xs12 == nullptr || ! xs12->proc.snapshot (*rom, *mem)) { say ("Primero elige la carpeta con las EPROM de la SP-12 Turbo.", true); return; }
        job.work = [=] (RiddimJob& j) { if (kit) { j.step ("La SP-12 Turbo carga los 8 sonidos del kit...", -1); return romwaves::sp12Kit (index, *mem, j.text); } j.step ("La SP-12 Turbo carga segmentos, cancion y muestras...", -1); return romwaves::sp12Riddim (index, *rom, *mem, j.text); };
        job.done = [this, mem, say] (bool good) { if (good) { xs12->proc.putMemory (*mem, riddimJob->text); say (riddimJob->text, false); } else if (riddimJob->text.isNotEmpty()) say (riddimJob->text, true); };
    }
    else
    {
        if (mpc == nullptr || mpc->plugin == nullptr) { say ("La MPC3000 no esta abierta.", true); return; } const auto tmp = File::createTempFile (".hd");
        job.work = [=] (RiddimJob& j) { j.step ("Preparando el disco de la MPC3000: programa, sonidos y secuencias...", -1); if (kit) return romwaves::mpc3000Kit (index, tmp, j.text); return romwaves::mpc3000Riddim (index, tmp, j.text); };
        job.done = [this, tmp, say, kit] (bool good) { if (! good) { if (riddimJob->text.isNotEmpty()) say (riddimJob->text, true); tmp.deleteFile(); return; } mpcRiddim (tmp); tmp.deleteFile(); Component::SafePointer<MainComponent> safe (this);
            AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::InfoIcon).withTitle (kit ? "MPC3000 - Kits" : "MPC3000 - Riddims").withMessage (riddimJob->text + (kit ? ".\nLa MPC3000 se enciende con el disco del kit y lo carga sola: despues, toca los pads (PAD BANK cambia de banco)." : ".\nLa MPC3000 se enciende con el disco del riddim y lo carga sola: despues, PLAY START.")).withButton ("Aceptar").withParentComponent (this), [safe] (int) { if (safe != nullptr) safe->openMpcRiddim(); }); };
    }
    job.launchThread();
}
// La MPC3000 lee al encender STARTUP.APS y STARTUP.ALL de su disco SCSI. El riddim va en un disco aparte: el del usuario no se toca y vuelve a su sitio la proxima vez
static File mpcSettings() { return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("MPC3000-Studio").getChildFile ("settings.xml"); }
static const char* const kRiddimDisk = "MPC3000-RIDDIM.hd";
void MainComponent::restoreMpcDisk()
{
    const auto f = mpcSettings(); auto x = parseXML (f); if (x == nullptr || File (x->getStringAttribute ("scsi")).getFileName() != kRiddimDisk) return; x->setAttribute ("scsi", props->getUserSettings()->getValue ("mpc3000OwnDisk", f.getSiblingFile ("MPC3000-SCSI.hd").getFullPathName())); x->writeTo (f);
}
void MainComponent::mpcRiddim (const File& disk)
{
    { std::unique_ptr<juce::SpinLock::ScopedLockType> l; if (studio_ != nullptr) l = std::make_unique<juce::SpinLock::ScopedLockType> (studio_->lock); mpcAux.proc = nullptr; } mpc->editor.reset(); mpc->plugin.reset();
    const auto f = mpcSettings(), hd = f.getSiblingFile (kRiddimDisk); if (auto x = parseXML (f)) { const auto was = x->getStringAttribute ("scsi"); if (File (was).getFileName() != kRiddimDisk) { props->getUserSettings()->setValue ("mpc3000OwnDisk", was.isNotEmpty() ? was : f.getSiblingFile ("MPC3000-SCSI.hd").getFullPathName()); props->saveIfNeeded(); } x->setAttribute ("scsi", hd.getFullPathName()); x->setAttribute ("core", true); hd.deleteFile(); disk.copyFileTo (hd); x->writeTo (f); }
}
void MainComponent::openMpcRiddim()
{
    const auto vst3 = File (props->getUserSettings()->getValue ("mpc3000Vst3")); riddimLoading = true; loadMpcPlugin (vst3.exists() ? vst3 : findMpcVst3()); riddimLoading = false; mpcAspect = 0; showMpc(); Component::SafePointer<MainComponent> safe (this); for (int ms : { 200, 900 }) Timer::callAfterDelay (ms, [safe] { if (safe != nullptr && safe->mpcVisible()) safe->resized(); });
}
}
