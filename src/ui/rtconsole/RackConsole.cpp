#include "ui/rtconsole/RackConsole.h"
#include "ui/InAppWindow.h"
#include "ui/UiPrefs.h"

namespace syntri::rtui
{
using namespace juce;

namespace
{
    /** Ventana: barra con el interruptor de activacion + la consola. */
    class Holder : public Component
    {
    public:
        Holder (ConsoleView* v, std::function<bool()> isOn, std::function<void (bool)> setOn, String whatS)
            : view (v), what (std::move (whatS)), on (std::move (isOn)), set (std::move (setOn))
        {
            addAndMakeVisible (view);
            sw = std::make_unique<Switch> ("USAR COMO MEZCLADOR " + what.toUpperCase(), "lit", on(), [this] { set (! on()); repaint(); return on(); }, 9);
            addAndMakeVisible (*sw);
            sw->setTooltip ("Encendido: cada canal del Channel Rack suena por su tira de la consola (volumen, paneo, mute y solo los pone la consola). "
                            "Apagado: mezcla normal del rack.");
        }
        ~Holder() override { removeChildComponent (view); delete view; }
        void paint (Graphics& g) override
        {
            g.fillAll (Colour (0xff161618));
            g.setColour (Colour (0xffb9b39f)); g.setFont (uiFont (10, false));
            g.drawText (on() ? "La consola esta mezclando " + what + " (sus faders y paneos normales no se usan mientras este activa)."
                             : "Consola apagada: " + what + " usa su mezcla normal.",
                        getLocalBounds().withHeight (30).withTrimmedLeft (330), Justification::centredLeft, true);
        }
        void resized() override
        {
            sw->setBounds (8, 5, 310, 20);
            view->setBounds (getLocalBounds().withTrimmedTop (30));
        }
        ConsoleView* view;
    private:
        String what;
        std::function<bool()> on; std::function<void (bool)> set;
        std::unique_ptr<Switch> sw;
    };
}

static ConsoleTarget rackTarget (seq::SequencerEngine& e, std::function<String (int)> nf)
{
    ConsoleTarget t;
    t.title = "CONSOLA RETRACKER  -  Channel Rack (CREAR)"; t.prefKey = "rackConsole"; t.what = "el Channel Rack";
    t.attach = [&e] (rtc::Console* c) { e.setConsole (c); };
    t.lock = [&e]() -> SpinLock& { return e.getConsoleLock(); };
    t.rate = [&e] { return e.getDeviceRate(); };
    t.tempo = [&e] { return e.getTempo(); };
    t.count = [&e] { return e.getNumInstruments(); };
    t.name = std::move (nf);
    t.colour = [&e] (int i) { const auto col = e.channelColour[(size_t) jlimit (0, seq::SequencerEngine::maxChannels - 1, i)]; return col != 0 ? Colour (col) : Colour::fromHSV ((float) i * 0.13f, 0.55f, 0.95f, 1.0f); };
    t.playing = [&e] { return e.isPlaying(); };
    t.position = [&e] { return (double) e.getCurrentTick() * 60.0 / (jmax (1.0, e.getTempo()) * seq::PPQ); };
    return t;
}

RackConsoleManager::RackConsoleManager (seq::SequencerEngine& e, std::function<String (int)> nf) : RackConsoleManager (rackTarget (e, std::move (nf))) {}

RackConsoleManager::RackConsoleManager (ConsoleTarget t) : target (std::move (t))
{
    if (auto v = JSON::parse (UiPrefs::get().getValue (target.prefKey + "Mix")); v.isObject()) model.fromVar (v);
    syncChannels (true);
    if (auto v = JSON::parse (UiPrefs::get().getValue (target.prefKey + "Mix")); v.isObject()) model.fromVar (v);
    if (UiPrefs::get().getBoolValue (target.prefKey + "On", false)) setEnabled (true);
    startTimer (400);
}

RackConsoleManager::~RackConsoleManager()
{
    stopTimer();
    target.attach (nullptr);
    if (dirty) save();
    if (window != nullptr) delete window.getComponent();
}

void RackConsoleManager::attach()
{
    const double sr = target.rate();
    {
        const SpinLock::ScopedLockType sl (target.lock());
        if (std::abs (sr - preparedRate) > 0.5)
        {
            console.prepare (sr, 4096);
            console.setNumChannels ((int) model.ch.size());
            preparedRate = sr;
        }
    }
    model.bpm = target.tempo();
    model.pushTo (console);
    target.attach (enabled ? &console : nullptr);
}

void RackConsoleManager::setEnabled (bool on)
{
    enabled = on;
    UiPrefs::set (target.prefKey + "On", on);
    if (on) attach();
    else target.attach (nullptr);
}

void RackConsoleManager::setDesk (const String& d)
{
    model.desk = d == "digital" ? "digital" : "analog";
    if (view != nullptr) view->showDesk (model.desk);
    save();
}

void RackConsoleManager::syncChannels (bool force)
{
    const int n = jmin (target.count(), (int) rtc::Console::maxChannels);
    bool changed = force || n != (int) model.ch.size();
    for (int i = 0; i < n && ! changed; ++i)
        if (model.ch[(size_t) i].name != target.name (i)) changed = true;
    if (! changed) return;
    std::vector<ConsoleChannel> chans;
    for (int i = 0; i < n; ++i)
    {
        ConsoleChannel c;
        c.role = "ch" + String (i + 1);
        c.name = target.name ? target.name (i) : "Canal " + String (i + 1);
        c.colour = target.colour ? target.colour (i) : Colour::fromHSV ((float) i * 0.13f, 0.55f, 0.95f, 1.0f);
        c.tools = false;
        c.s = rtc::ChannelSettings::defaultsFor (c.role);
        c.s.tube = 20;
        // conserva los ajustes de los canales que ya estaban
        for (auto& old : model.ch) if (old.role == c.role) c.s = old.s;
        chans.push_back (c);
    }
    model.ch = std::move (chans);
    {
        const SpinLock::ScopedLockType sl (target.lock());
        console.setNumChannels (n);
    }
    model.pushTo (console);
    if (view != nullptr) view->rebuild();
}

void RackConsoleManager::save()
{
    UiPrefs::set (target.prefKey + "Mix", JSON::toString (model.toVar(), true));
    dirty = false;
}

void RackConsoleManager::timerCallback()
{
    syncChannels (false);
    if (enabled && std::abs (target.rate() - preparedRate) > 0.5) attach();
    if (std::abs (target.tempo() - model.bpm) > 0.01) { model.bpm = target.tempo(); console.setBpm (model.bpm); }
    if (dirty && Time::getMillisecondCounter() - dirtyAt > 800) save();
}

void RackConsoleManager::openWindow (Component* centreAround)
{
    if (window != nullptr) { window->toFront (true); return; }
    if (preparedRate <= 0)
    {
        const SpinLock::ScopedLockType sl (target.lock());
        console.prepare (target.rate(), 4096);
        preparedRate = target.rate();
        console.setNumChannels ((int) model.ch.size());
    }
    model.pushTo (console);
    view = new ConsoleView (console, model);
    view->showTransport = [] { return false; };
    view->onChanged = [this] { dirty = true; dirtyAt = Time::getMillisecondCounter(); };
    view->isPlaying = [this] { return target.playing ? target.playing() : true; };
    view->position = [this] { return target.position ? target.position() : 0.0; };
    auto* holder = new Holder (view, [this] { return enabled; }, [this] (bool on) { setEnabled (on); }, target.what);
    holder->setSize (1400, 900);
    auto* w = new InAppWindow (target.title, holder, true, centreAround, true);
    if (auto* par = w->getParentComponent()) w->setBounds (par->getLocalBounds().reduced (20));
    window = w;
    // al cerrar, la vista desaparece (la consola sigue mezclando si esta activa)
    struct Watch : public ComponentListener
    {
        RackConsoleManager* m;
        void componentBeingDeleted (Component&) override { m->view = nullptr; delete this; }
    };
    auto* wl = new Watch(); wl->m = this;
    holder->addComponentListener (wl);
}
}
