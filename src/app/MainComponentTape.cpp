// La grabadora B-16 y la consola 1604 dentro de XStudio, y la barra que manda cualquier maquina de estudio a la cinta
#include "app/MainComponent.h"
#include "app/MachineTabs.h"
#include "core/Processing.h"
#include "ui/UiPrefs.h"

namespace syntri
{
using namespace juce;

//============================================================ sonido
void MainComponent::TapeRoom::start (double rate, int n)
{
    if (rate == preparedRate && n <= preparedBlock) return; preparedRate = rate; preparedBlock = jmax (n, preparedBlock, 512); for (AudioProcessor* p : { static_cast<AudioProcessor*> (&proc), static_cast<AudioProcessor*> (&desk) }) { p->setRateAndBufferSizeDetails (rate, preparedBlock); p->prepareToPlay (rate, preparedBlock); }
}
void MainComponent::TapeRoom::takeInput (const float* const* in, int channels, int n, double rate) 
{
    start (rate, n); { const SpinLock::ScopedTryLockType l (feedLock); if (l.isLocked() && feeder != nullptr) feeder->takeInput (in, channels, n, rate); }
    micIn = in; micChannels = in != nullptr && mic.load() ? jmin (16, channels) : 0; if (micChannels > 0) { proc.hostInput (in, micChannels, n); desk.hostInput (in, micChannels, n); }
}
void MainComponent::TapeRoom::addTo (AudioBuffer<float>& out, int n, double rate)
{
    passed = false; { const SpinLock::ScopedTryLockType l (feedLock); if (l.isLocked() && feeder != nullptr) feeder->addTo (out, n, rate); }
    if (! passed) run (out, n, rate); micChannels = 0;      // sin maquina, o si suena directa: la cinta y la consola van igual
}
void MainComponent::TapeRoom::run (AudioBuffer<float>& out, int n, double rate)
{
    if (n > tmp.getNumSamples() || out.getNumChannels() < 1) return; start (rate, n);
    // primero la cinta, luego la consola: la vuelta llega en el mismo bloque. Con la consola apagada, la grabadora suena sola
    for (AudioProcessor* p : { static_cast<AudioProcessor*> (&proc), static_cast<AudioProcessor*> (&desk) }) { midi.clear(); AudioBuffer<float> view (tmp.getArrayOfWritePointers(), 2, n); view.clear(); p->processBlock (view, midi); out.addFrom (0, 0, view, 0, 0, n); out.addFrom (out.getNumChannels() > 1 ? 1 : 0, 0, view, 1, 0, n); }
}
bool MainComponent::TapeRoom::pass (const AudioBuffer<float>& machine, AudioProcessor* p, AudioBuffer<float>& out, int n, double rate, const AudioBuffer<float>* const* extra, const float* gains, int extras)
{
    if (! linked.load() || (! proc.powered() && ! desk.powered())) return false;
    start (rate, n);
    const float* in[16] {}; int to = first.load();
    if (separate.load() && p != nullptr && p->getBusCount (false) > 1)
    {
        // salidas separadas: un canal de la consola para cada una (las estereo se suman)
        if (n > tmp.getNumSamples()) return false;
        AudioBuffer<float> one (sums.getArrayOfWritePointers(), 16, n);
        for (int b = 1; b < p->getBusCount (false) && to < 16; ++b)
        {
            const auto* bus = p->getBus (false, b); if (bus == nullptr || ! bus->isEnabled()) continue; const int k = p->getChannelIndexInProcessBlockBuffer (false, b, 0); if (k >= machine.getNumChannels()) break;
            if (bus->getNumberOfChannels() > 1 && k + 1 < machine.getNumChannels()) { one.copyFrom (to, 0, machine, k, 0, n); one.addFrom (to, 0, machine, k + 1, 0, n); one.applyGain (to, 0, n, 0.5f); in[to] = one.getReadPointer (to); } else in[to] = machine.getReadPointer (k);
            ++to;
        }
    }
    else { in[to] = machine.getReadPointer (0); if (to + 1 < 16) in[to + 1] = machine.getReadPointer (jmin (1, machine.getNumChannels() - 1)); }
    int taken = separate.load() ? jmax (0, to - first.load()) : 2;
    for (int e = 0; e < extras; ++e, taken += 2)      // estudio MIDI: cada maquina en los dos canales siguientes; las que no caben, en el ultimo par
    {
        if (first.load() + taken + 1 >= 16) taken = 14 - first.load(); if (taken < 0) break;
        for (int c = 0; c < 2; ++c) { const int k = first.load() + taken + c; const auto* s = extra[e]->getReadPointer (jmin (c, extra[e]->getNumChannels() - 1)); if (in[k] == pairs.getReadPointer (k)) pairs.addFrom (k, 0, s, n, gains[e]); else { if (in[k] != nullptr) pairs.copyFrom (k, 0, in[k], n); else pairs.clear (k, 0, n); pairs.addFrom (k, 0, s, n, gains[e]); in[k] = pairs.getReadPointer (k); } }
    }
    used = taken;
    for (int c = 0, k = 0; k < 16 && c < jmin (2, micChannels); ++k) if (auto*& q = in[(first.load() + taken + k) % 16]; q == nullptr) q = micIn[c++];      // el microfono, en los canales que siguen a la maquina
    proc.hostInput (in, 16, n); desk.hostInput (in, 16, n); run (out, n, rate); passed = true; return true;
}
// el microfono entra por los dos canales que siguen a la maquina (1 y 2 si no hay): se abren y dejan de escuchar la cinta
void MainComponent::TapeRoom::openMic (bool b)
{
    if (b) for (int c = 0; c < 2; ++c) { const String n (((feederIndex >= 0 && linked.load() ? first.load() + used.load() : 0) + c) % 16 + 1); desk.put ("tape" + n, 0); desk.put ("mute" + n, 0); desk.put ("pan" + n, 0.5f); }
    mic = b;
}
bool MainComponent::passToTape (const AudioBuffer<float>& m, AudioBuffer<float>& out, int n, double rate) { auto* t = tapeLink.load(); return t != nullptr && t->pass (m, nullptr, out, n, rate); }

void MainComponent::openOutputs (AudioProcessor& p) { for (int b = 1; b < p.getBusCount (false); ++b) if (auto* bus = p.getBus (false, b); bus != nullptr && ! bus->isEnabled()) bus->enable (true); }

//============================================================ las maquinas al multipista, en tiempo real
std::vector<MachineTake::Source> MainComponent::takeSources (int mode) const
{
    std::vector<MachineTake::Source> v; const int seen = studio_ != nullptr && studio_->active.load() ? studio_->master.load() : feedingMachine(); if (seen < 0 || machineTabs == nullptr) return v; const String name (machineTabs->names[seen]);
    if (mode != MachineTake::perChannel) { v.push_back ({ -1, 0, name + (studio_ != nullptr && studio_->active.load() ? " y estudio" : ""), mode == MachineTake::stereo }); return v; }
    if (auto* p = machineProcessor()) for (int b = 1; b < p->getBusCount (false) && v.size() < 32; ++b) if (auto* bus = p->getBus (false, b); bus != nullptr && bus->isEnabled()) v.push_back ({ -1, b, bus->getName() + " - " + name, bus->getNumberOfChannels() > 1 });
    if (v.empty()) v.push_back ({ -1, 0, name, true });
    if (studio_ != nullptr && studio_->active.load()) for (int i = 0; i < Studio::N; ++i) if (i != seen && (studio_->slots[(size_t) i].on.load() || i == studio_->visible.load())) v.push_back ({ i, 0, machineTabs->names[i], true });
    return v;
}
String MainComponent::startTake (int mode)
{
    if (take.active()) finishTake(); const auto from = takeSources (mode); if (from.empty()) return "Abre una maquina para grabarla"; auto* dev = engine.getDeviceManager().getCurrentAudioDevice(); const double rate = dev != nullptr ? dev->getCurrentSampleRate() : 48000.0;
    String err; if (! take.start ((MachineTake::Mode) mode, from, rate, err)) return err;
    // cada una en una pista vacia, o en una nueva si no quedan; empieza donde este el cursor del multipista
    takeTracks.clear(); takeStart = session.cursor; int next = 0;
    for (const auto& f : from)
    {
        const auto empty = [this] (int i) { const auto& t = session.getState().tracks[(size_t) i]; return t.clips.empty() && ! t.midi; }; const auto count = [this] { return (int) session.getState().tracks.size(); }; while (next < count() && ! empty (next)) ++next;
        int t = next < count() ? next++ : session.addTrack(); if (t < 0) { take.cancel(); takeTracks.clear(); return "El multipista no tiene sitio para " + String ((int) from.size()) + " pistas mas"; } if (t >= next) next = t + 1; takeTracks.push_back (t); session.modify ("Pista para grabar", [t, n = f.name] (SessionState& s) { s.tracks[(size_t) t].name = n; });
    }
    takeAux = engine.getAuxSource(); takeLink = &take; return {};
}
void MainComponent::finishTake()
{
    if (! take.active()) return; takeLink = nullptr; const auto tracks = std::exchange (takeTracks, {}); auto parts = take.finish(); if (takeAux != nullptr && visibleMachine() < 0 && engine.getAuxSource() == takeAux) engine.setAuxSource (auxBeforeAsr); takeAux = nullptr;
    if (parts.empty()) { multiView->repaint(); return; }
    // pasar una toma larga a la frecuencia de la sesion tarda: en otro hilo, y al acabar entran todas las pistas de una vez (un solo Deshacer)
    std::vector<int> uids; for (int t : tracks) uids.push_back (isPositiveAndBelow (t, (int) session.getState().tracks.size()) ? session.getState().tracks[(size_t) t].uid : -1);
    ++takesSaving; const auto what = parts.size() == 1 ? parts[0].name : String ("maquinas en pistas");
    Thread::launch ([safe = SafePointer<MainComponent> (this), parts = std::make_shared<std::vector<MachineTake::Result>> (std::move (parts)), uids, what, start = jmax (0.0, takeStart), rate = session.getSampleRate()]
    {
        auto made = std::make_shared<std::vector<std::pair<int, std::shared_ptr<ClipAudio>>>>();
        for (size_t i = 0; i < parts->size() && i < uids.size(); ++i)
        {
            auto& p = (*parts)[i]; if (p.audio.getMagnitude (0, p.audio.getNumSamples()) < 1.0e-5f && parts->size() > 1) continue;
            auto a = std::make_shared<ClipAudio>(); a->buffer = resampleBuffer (p.audio, p.rate, rate); p.audio.setSize (0, 0); a->name = p.name; a->buildPeaks(); made->emplace_back (uids[i], a);
        }
        MessageManager::callAsync ([safe, made, what, start, rate]
        {
            if (safe == nullptr) return; auto& ses = safe->session; --safe->takesSaving; if (made->empty()) return;
            std::vector<std::pair<int, Clip>> clips; for (auto& [uid, a] : *made) { Clip c; c.id = ses.nextClipId(); c.audio = a; c.start = start; c.length = a->buffer.getNumSamples() / rate; ses.selectedClip = c.id; clips.emplace_back (uid, c); }
            ses.modify ("Grabar " + what, [clips] (SessionState& st) { for (auto& [uid, c] : clips) for (auto& t : st.tracks) if (t.uid == uid) t.clips.push_back (c); }); safe->multiView->repaint();
        });
    });
}
// al salir de las maquinas con una toma en marcha, la maquina sigue sonando y grabandose mientras miras otra sala; al cambiar a otra maquina suelta, la toma se cierra
void MainComponent::keepTake()
{
    if (! take.active() || takeAux == nullptr) return; if (visibleMachine() < 0) { if (engine.getAuxSource() != takeAux) { auxBeforeAsr = engine.getAuxSource(); engine.setAuxSource (takeAux); } return; }
    if (engine.getAuxSource() == takeAux) return; if (studio_ != nullptr && studio_->active.load()) takeAux = engine.getAuxSource(); else finishTake();
}

//============================================================ la barra bajo las pestanas
struct MainComponent::TapeBar : public Component, private Timer
{
    MainComponent& o; ComboBox dest, takeMode; int shownSources = -1; ToggleButton link { "POR LA CONSOLA" }, mic { "MICROFONO / LINEA" }; ComboBox mode, tracks; TextButton rec { "GRABAR" }, stop { "PARAR" }, play { "OIR CINTA" }, desk { "Ver las dos" }; Label info; int shownMachine = -2, shownCount = -1;
    explicit TapeBar (MainComponent& m) : o (m)
    {
        for (auto* c : std::initializer_list<Component*> { &dest, &takeMode, &link, &mode, &tracks, &rec, &stop, &play, &desk, &mic, &info }) { addAndMakeVisible (c); c->setWantsKeyboardFocus (false); }
        link.setTooltip ("La maquina entra por los canales de la consola 1604 (con su ecualizador, efectos y faders) en vez de sonar directa"); rec.setTooltip ("Prepara la cinta: empieza a grabar sola, desde el cero, en cuanto suene el primer golpe de la maquina. Lo ya grabado suena a la vez"); mode.setTooltip ("Que se graba: la mezcla estereo de la maquina o cada salida en su pista"); tracks.setTooltip ("Desde que pista de la B-16 (y canal de la consola)");
        rec.setColour (TextButton::buttonColourId, Colour (0xff7a2420)); info.setFont (FontOptions (12.5f)); info.setColour (Label::textColourId, Colour (0xffc9ccd2)); info.setMinimumHorizontalScale (0.6f);
        dest.addItem ("En la cinta B-16", 1); dest.addItem ("En el MULTIPISTA", 2); dest.setSelectedId (UiPrefs::get().getIntValue ("grabarMaquinas", 2), dontSendNotification); dest.setTooltip ("Donde graba el boton GRABAR lo que suena en las maquinas"); dest.onChange = [this] { UiPrefs::set ("grabarMaquinas", dest.getSelectedId()); refresh(); resized(); repaint(); };
        takeMode.setTooltip ("Una pista estereo, una mono, o una pista por canal: cada salida separada de la maquina y, con el estudio MIDI, cada maquina en la suya"); takeMode.onChange = [this] { UiPrefs::set ("grabarModo", takeMode.getSelectedId()); };
        link.onClick = [this] { route (link.getToggleState()); }; mode.onChange = [this] { o.tapeRoom().separate = mode.getSelectedId() == 2; fill(); if (o.tapeRoom().linked.load()) route (true); }; tracks.onChange = [this] { if (tracks.getSelectedId() > 0) { o.tapeRoom().first = tracks.getSelectedId() - 1; if (o.tapeRoom().linked.load()) route (true); } };
        rec.onClick = [this] { if (toMulti()) { if (o.take.active()) o.finishTake(); else if (const auto e = o.startTake (jmax (1, takeMode.getSelectedId())); e.isNotEmpty()) { said = e; saidUntil = Time::getMillisecondCounter() + 5000; } refresh(); return; } auto& p = o.tapeRoom().proc; route (true); for (int t = 1; t <= 16; ++t) p.put ("arm" + String (t), t > first() && t <= first() + count() ? 1.0f : 0.0f); p.waitForSound (true); refresh(); };
        stop.onClick = [this] { if (toMulti()) { const int n = o.take.count(); const bool any = o.take.active() && ! o.take.isWaiting(); o.finishTake(); if (any) { said = String (n) + (n == 1 ? " pista grabada" : " pistas grabadas") + ": pulsa VER MULTIPISTA"; saidUntil = Time::getMillisecondCounter() + 8000; } refresh(); return; } auto& p = o.tapeRoom().proc; const bool was = p.machine().recording() && ! p.isWaiting(); p.waitForSound (false); p.press (b16::Command::stop); if (was) { const int next = first() + count(); if (next < 16) { o.tapeRoom().first = next; link.setToggleState (o.tapeRoom().linked.load(), dontSendNotification); Timer::callAfterDelay (400, [s = SafePointer<TapeBar> (this)] { if (s != nullptr) { s->fill(); s->route (true); } }); } } else for (int t = 1; t <= 16; ++t) p.put ("arm" + String (t), 0); };
        play.onClick = [this] { if (toMulti()) { o.setSection (StudioNav::multipista); return; } auto& p = o.tapeRoom().proc; if (! o.tapeRoom().linked.load()) route (true); p.waitForSound (false); p.press (b16::Command::play); p.press (b16::Command::zero); }; desk.onClick = [this] { o.showTape (true, true); };
        mic.setTooltip ("Abre las entradas de tu tarjeta de sonido en los canales 1, 2... Con altavoces puede acoplarse: usa auriculares"); mic.onClick = [this] { o.tapeRoom().openMic (mic.getToggleState()); refresh(); };
        startTimerHz (8);
    }
    // al abrir la consola con una maquina sonando: entra por los primeros canales cuya pista esta vacia
    void plug() { auto& t = o.tapeRoom(); if (t.feederIndex < 0 || t.linked.load()) return; fill(); shownMachine = o.feedingMachine(); shownCount = outputs() + 100 * others(); for (int c = 0; c + count() <= 16; ++c) { bool used = false; for (int k = 0; k < count(); ++k) used = used || t.proc.machine().tape->has (c + k); if (used) continue; t.first = c; tracks.setSelectedId (c + 1, dontSendNotification); route (true); return; } }
    String said; uint32 saidUntil = 0; bool toMulti() const { return dest.getSelectedId() == 2 && ! o.tapeVisible(); }
    void fillTake() { const int n = (int) o.takeSources (MachineTake::perChannel).size(); if (n == shownSources) return; shownSources = n; const int was = takeMode.getSelectedId() > 0 ? takeMode.getSelectedId() : UiPrefs::get().getIntValue ("grabarModo", 1); takeMode.clear (dontSendNotification); takeMode.addItem ("Una pista estereo", 1); takeMode.addItem ("Una pista mono", 2); takeMode.addItem ("Por canales (" + String (n) + (n == 1 ? " pista)" : " pistas)"), 3); takeMode.setSelectedId (was, dontSendNotification); }
    int first() const { return o.tape != nullptr ? o.tape->first.load() : 0; }
    int outputs() const { auto* p = o.machineProcessor(); int n = 0; if (p != nullptr) for (int b = 1; b < p->getBusCount (false); ++b) n += p->getBus (false, b)->isEnabled() ? 1 : 0; return n; }
    int others() const { int n = 0; if (o.studio_ != nullptr && o.studio_->active.load()) for (int i = 0; i < Studio::N; ++i) n += i != o.studio_->master.load() && (o.studio_->slots[(size_t) i].on.load() || i == o.studio_->visible.load()) ? 1 : 0; return n; }      // las del estudio MIDI, dos canales cada una
    int own() const { return mode.getSelectedId() == 2 ? jmax (1, outputs()) : 2; }
    int count() const { return jmin (16 - first(), own() + 2 * others()); }
    void fill()
    {
        const int outs = outputs(), was = mode.getSelectedId(); mode.clear (dontSendNotification); mode.addItem ("Mezcla estereo (2 pistas)", 1); if (outs > 1) mode.addItem ("Por canales (" + String (jmin (16, outs)) + " pistas)", 2); mode.setSelectedId (was == 2 && outs > 1 ? 2 : 1, dontSendNotification); if (o.tape != nullptr) o.tape->separate = mode.getSelectedId() == 2;
        tracks.clear (dontSendNotification); for (int t = 0; t < 16; ++t) { const int n = mode.getSelectedId() == 2 ? jmax (1, outs) : 2, e = jmin (16, t + n); if (n == 2 && t == 15) break; tracks.addItem (e - t > 1 ? "Pistas " + String (t + 1) + " a " + String (e) : "Pista " + String (t + 1), t + 1); } if (o.tape != nullptr && tracks.indexOfItemId (first() + 1) < 0) o.tape->first = 0; tracks.setSelectedId (first() + 1, dontSendNotification);
    }
    // los canales elegidos escuchan la maquina, abiertos y con su sitio en el estereo
    void route (bool b)
    {
        auto& t = o.tapeRoom(); auto& p = t.desk; if (b && ! p.powered()) p.setPowered (true); t.separate = mode.getSelectedId() == 2; if (b) for (int k = 0; k < count(); ++k) { const String n (first() + k + 1); p.put ("tape" + n, 0); p.put ("mute" + n, 0); p.put ("src" + n, 0); p.put ("pan" + n, k < own() && mode.getSelectedId() == 2 ? 0.5f : (k - (k < own() ? 0 : own())) % 2 == 0 ? 0.0f : 1.0f); } t.linked = b; link.setToggleState (b, dontSendNotification); refresh();
    }
    void refresh()
    {
        const bool multi = toMulti(); dest.setVisible (! o.tapeVisible()); takeMode.setVisible (multi); for (auto* c : std::initializer_list<Component*> { &link, &mode, &tracks }) c->setVisible (! multi); play.setButtonText (multi ? "VER MULTIPISTA" : "OIR CINTA");
        if (multi)
        {
            fillTake(); mic.setVisible (false); desk.setVisible (false); const int m = o.feedingMachine(); const bool on = o.take.active(); rec.setEnabled (m >= 0); takeMode.setEnabled (! on); dest.setEnabled (! on); String s;
            if (on && o.take.isWaiting()) s = "Lista: empieza a grabar con el primer sonido"; else if (on) { const int t = (int) o.take.seconds(); s = "GRABANDO " + String (t / 60) + ":" + String (t % 60).paddedLeft ('0', 2) + " en " + String (o.take.count()) + (o.take.count() == 1 ? " pista" : " pistas"); } else if (o.takesSaving > 0) s = "Guardando las pistas..."; else s = Time::getMillisecondCounter() < saidUntil ? said : String ("Graba lo que toques, en tiempo real, en pistas del multipista");
            info.setText (s, dontSendNotification); rec.setButtonText (on ? "GRABANDO" : "GRABAR"); rec.setToggleState (on, dontSendNotification); resized(); return;
        }
        dest.setEnabled (true); rec.setButtonText ("GRABAR"); rec.setToggleState (false, dontSendNotification);
        const int m = o.feedingMachine(), n = outputs() + 100 * others(); const bool here = o.tapeVisible(); mic.setVisible (here); desk.setVisible (! here); mic.setToggleState (o.tape != nullptr && o.tape->mic.load(), dontSendNotification); link.setEnabled (m >= 0); rec.setEnabled (m >= 0); if (m != shownMachine || n != shownCount) { shownMachine = m; shownCount = n; fill(); if (o.tape != nullptr && o.tape->linked.load()) route (true); }
        String s ("Graba esta maquina en la B-16: elige pistas y pulsa GRABAR"); bool on = false; if (here) s = m < 0 ? String ("Ninguna maquina conectada: abre la pestana de una maquina y vuelve; seguira sonando por aqui") : String (o.machineTabs != nullptr ? o.machineTabs->names[m] : "La maquina") + (o.tape->linked.load() ? " suena por los canales desde el " + String (first() + 1) : String (" suena directa: marca POR LA CONSOLA")); if (here && o.tape->mic.load()) s << "   -   MICROFONO ABIERTO"; if (o.tape != nullptr) { auto& p = o.tape->proc; auto& mc = p.machine(); const int c = (int) std::abs (mc.counter()); const String at = String (c / 60) + ":" + String (c % 60).paddedLeft ('0', 2); if (p.isWaiting()) { s = "LISTA: dale PLAY a la maquina y la cinta arranca con el primer golpe"; on = Time::getMillisecondCounter() / 300 % 2 == 0; } else if (mc.recording()) { s = "GRABANDO   " + at; on = true; } else if (mc.mode() == b16::Mode::play) s = "Suena la cinta   " + at; else if (p.message().isNotEmpty()) s = p.message(); link.setToggleState (o.tape->linked.load(), dontSendNotification); }
        info.setText (s, dontSendNotification); const auto c = Colour (on ? 0xffd8362c : 0xff7a2420); if (rec.findColour (TextButton::buttonColourId) != c) rec.setColour (TextButton::buttonColourId, c);
    }
    void timerCallback() override { if (isVisible()) refresh(); }
    void paint (Graphics& g) override { theme::drawPanelTop (g, getLocalBounds()); g.setColour (theme::text); g.setFont (FontOptions (13.0f, Font::bold)); g.drawText (o.tapeVisible() ? "CINTA B-16" : "GRABAR", 12, 0, 90, getHeight(), Justification::centredLeft); }
    void resized() override { auto r = getLocalBounds().reduced (4, 5); r.removeFromLeft (94); auto put = [&r] (Component& c, int w) { c.setBounds (r.removeFromLeft (w)); r.removeFromLeft (6); }; if (! o.tapeVisible()) { r.removeFromLeft (-24); put (dest, 146); } if (toMulti()) { put (takeMode, 186); put (rec, 92); put (stop, 74); put (play, 126); info.setBounds (r); return; } put (link, 136); put (mode, 176); put (tracks, 120); put (rec, 82); put (stop, 74); put (play, 86); { auto both = r; desk.setBounds (both.removeFromLeft (96)); } put (mic, 156); if (desk.isVisible()) r.setLeft (r.getX() - 60); info.setBounds (r); }
};

//============================================================ las dos pestanas
MainComponent::TapeRoom& MainComponent::tapeRoom()
{
    if (tape == nullptr)
    {
        tape = std::make_unique<TapeRoom>(); auto& p = tape->proc; p.pullFromHost = [this] { sessionToTape(); };
        auto& d = tape->desk; auto both = [this] { showTape (lastMachine == kDesk, ! tape->both); }; auto shown = [this] { return tape != nullptr && tape->both; }; p.showBoth = both; p.bothShown = shown; d.showBoth = both; d.bothShown = shown;
        // las exportaciones de la cinta se mezclan con los mandos de la consola
        p.deskMix = [this]() -> std::function<void (const AudioBuffer<float>&, const bool*, AudioBuffer<float>&)>
        {
            if (! tape->desk.powered()) return {}; auto s = tape->desk.setup(); for (auto& c : s.ch) c.solo = false; s.auxSolo[0] = s.auxSolo[1] = s.retSolo = false; struct Mix { ::desk::Mixer m; AudioBuffer<float> direct { 16, 512 }; }; auto m = std::make_shared<Mix>(); m->m.prepare (tape->proc.machine().tape->rate(), 512); m->m.set (s);
            return [m] (const AudioBuffer<float>& t, const bool* has, AudioBuffer<float>& x) { const float* in[16]; for (int c = 0; c < 16; ++c) in[c] = has[c] ? t.getReadPointer (c) : nullptr; ::desk::Outs o; o.main[0] = x.getWritePointer (0); o.main[1] = x.getWritePointer (1); m->m.process (in, m->direct.getArrayOfWritePointers(), o, nullptr, nullptr, x.getNumSamples()); };
        };
        p.sendToHost = [this] (AudioBuffer<float> b, double rate) { if (std::abs (rate - session.getSampleRate()) > 0.5) b = resampleBuffer (b, rate, session.getSampleRate()); showMultitrackForTape(); const int t = session.addTrack(); if (t < 0) return; session.modify ("Mezcla de la B-16", [t] (SessionState& s) { s.tracks[(size_t) t].name = "Mezcla B-16"; }); multiView->insertAudio (session.makeAudio (std::move (b), session.getSampleRate(), "Mezcla B-16"), t, 0.0, "Mezcla de la B-16"); };
        MemoryBlock mb; if (xstudio::bridgeFolder ("B-16").getChildFile ("ultima sesion.b16").loadFileAsData (mb) && mb.getSize() > 0) p.setStateInformation (mb.getData(), (int) mb.getSize());      // la cinta que quedo puesta
        if (mb.reset(); xstudio::bridgeFolder ("Consola 1604").getChildFile ("ultima sesion.mesa").loadFileAsData (mb) && mb.getSize() > 0) d.setStateInformation (mb.getData(), (int) mb.getSize());
        tapeLink = tape.get();
    }
    return *tape;
}
void MainComponent::showMultitrackForTape() { if (! multitrackMode || visibleMachine() >= 0) { setMultitrackMode (false); setMultitrackMode (true); } }
bool MainComponent::tapeVisible() const { return tape != nullptr && tape->backdrop != nullptr && tape->backdrop->isVisible(); }
AudioProcessor* MainComponent::machineProcessor() const
{
    const int now = studio_ != nullptr && studio_->active.load() && feedingMachine() >= 0 ? studio_->master.load() : feedingMachine(); switch (now) { case 1: return &xs12->proc; case 2: return mpc->plugin.get(); case 3: return &xs81->proc; case 4: return &xs50->proc; case 5: return &xs01->proc; case 6: return &king->proc; default: break; } if (now >= 7 && now < kTape) if (const auto& r = roms[(size_t) now - 7]; r != nullptr) return r->proc.get(); return nullptr;
}
int MainComponent::feedingMachine() const { return tapeVisible() ? tape->feederIndex : visibleMachine(); }
void MainComponent::hideTape()
{
    if (! tapeVisible()) return; tape->feed (nullptr, -1); asrMidi.host = nullptr; asrMidi.xs12 = nullptr; tape->backdrop->setVisible (false); if (engine.getAuxSource() == tape.get()) engine.setAuxSource (auxBeforeAsr); resized();
}
void MainComponent::layoutTape (Rectangle<int> main)
{
    if (tapeBar == nullptr) { tapeBar = std::make_unique<TapeBar> (*this); addChildComponent (*tapeBar); resized(); return; }
    const bool bar = visibleMachine() >= 0 && ! big; tapeBar->setVisible (bar); if (bar) { static_cast<TapeBar&> (*tapeBar).refresh(); tapeBar->resized(); tapeBar->setBounds (main.withHeight (34)); tapeBar->toFront (false); }
    if (tape != nullptr && tape->backdrop != nullptr) { tape->backdrop->setBounds (bar ? main.withTrimmedTop (34) : main); auto a = tape->backdrop->getLocalBounds(); const bool two = tape->both, d = lastMachine == kDesk; tape->editor->setVisible (two || ! d); tape->deskEditor->setVisible (two || d); tape->editor->setBounds (two ? a.removeFromLeft ((a.getWidth() - 54) * 53 / 100) : a); if (two) a.removeFromLeft (54); tape->deskEditor->setBounds (a); tape->backdrop->repaint(); }
}
void MainComponent::showTape (bool console, bool both)
{
    auto& t = tapeRoom();
    if (t.backdrop == nullptr)
    {
        // el fondo: la manguera de 16 cables entre las dos maquinas
        struct Backdrop : Component, private Timer
        {
            TapeRoom& r; bool lit = false; explicit Backdrop (TapeRoom& t) : r (t) { startTimerHz (4); } void timerCallback() override { const bool now = r.proc.wired(); if (now != lit) { lit = now; repaint(); } }
            void paint (Graphics& g) override
            {
                g.fillAll (Colour (0xff17181b)); if (! r.both || r.editor == nullptr || r.deskEditor == nullptr) return; const float x0 = (float) r.editor->getRight(), x1 = (float) r.deskEditor->getX(), h = (float) getHeight(), w = x1 - x0; static const uint32 cols[8] { 0xffd8362c, 0xffe88a2c, 0xffe8cf3a, 0xff52c234, 0xff2fb3a0, 0xff2493d6, 0xff8a5fd0, 0xffb8bcc2 };
                for (int i = 0; i < 16; ++i) { const float y0 = h * (0.36f + 0.020f * (float) i), y1 = h * (0.30f + 0.024f * (float) i), sag = h * 0.05f; Path p; p.startNewSubPath (x0 - 2, y0); p.cubicTo (x0 + w * 0.45f, y0 + sag, x1 - w * 0.45f, y1 + sag, x1 + 2, y1); g.setColour (Colours::black.withAlpha (0.55f)); g.strokePath (p, PathStrokeType (5.2f)); const auto c = Colour (cols[i % 8]).withMultipliedBrightness (lit ? 1.0f : 0.35f); g.setColour (c); g.strokePath (p, PathStrokeType (3.2f)); g.setColour (Colours::white.withAlpha (lit ? 0.3f : 0.1f)); g.strokePath (p, PathStrokeType (0.9f)); for (float x : { x0 + 4, x1 - 4 }) { g.setColour (Colour (0xff9a9da2)); g.fillRoundedRectangle (Rectangle<float> (9, 6).withCentre ({ x, x < (x0 + x1) / 2 ? y0 + 1.5f : y1 + 1.5f }), 1.5f); } }
                g.setColour (Colour (lit ? 0xff8ae62c : 0xff6a6d70)); g.setFont (FontOptions (10.0f, Font::bold)); g.drawFittedText (lit ? "16\nPISTAS" : "SIN\nCABLE", Rectangle<float> (x0, h * 0.25f, w, 30).toNearestInt(), Justification::centred, 2);
            }
        };
        t.backdrop = std::make_unique<Backdrop> (t); std::unique_ptr<AudioProcessorEditor> ed (t.proc.createEditor()); ed->setResizable (false, false); t.editor = std::move (ed); t.backdrop->addAndMakeVisible (*t.editor); std::unique_ptr<AudioProcessorEditor> de (t.desk.createEditor()); de->setResizable (false, false); t.deskEditor = std::move (de); t.backdrop->addAndMakeVisible (*t.deskEditor); addChildComponent (*t.backdrop);
    }
    t.both = both;
    const int tab = console ? kDesk : kTape; if (tapeVisible()) { lastMachine = tab; ensureMachineTabs(); resized(); if (onTitleChanged) onTitleChanged (String ("XStudio Suite - [Maquinas de estudio: ") + (console ? "CONSOLA 1604]" : "B-16]")); return; }
    auto* playing = visibleMachine() >= 0 ? engine.getAuxSource() : nullptr; const int from = visibleMachine(); auto* host = asrMidi.host.load(); auto* keys = asrMidi.xs12.load();      // lo que sonaba sigue sonando, ahora por la consola
    const int prev = currentSection(); engine.stop(); sequencer.stop(); hideAsrRoom(); hideXs12(); hideMpc(); hideXs81(); hideXs50(); hideXs01(); hideKing(); hideRoms(); lastMachine = tab;
    if (xtrakerOwner != nullptr) xtrakerOwner->setVisible (false); waveView.setVisible (false); multiView->setVisible (false); createView->setVisible (false); createMode = false;
    t.backdrop->setVisible (true); t.backdrop->toFront (false); ensureMachineTabs(); if (engine.getAuxSource() != &t) { auxBeforeAsr = engine.getAuxSource(); engine.setAuxSource (&t); }
    if (playing != nullptr) { t.feed (playing, from); asrMidi.host = host; asrMidi.xs12 = keys; if (auto* b = static_cast<TapeBar*> (tapeBar.get())) b->plug(); }
    resized(); spectralBtn.setEnabled (false); noteSectionChange (prev); commands.commandStatusChanged(); if (onTitleChanged) onTitleChanged (String ("XStudio Suite - [Maquinas de estudio: ") + (console ? "CONSOLA 1604]" : "B-16]")); enableAllMidiInputs(); (console ? t.deskEditor : t.editor)->grabKeyboardFocus();
}
void MainComponent::closeTape()
{
    tapeBar.reset(); if (tape == nullptr) return; tapeLink = nullptr; tape->feed (nullptr, -1); if (engine.getAuxSource() == tape.get()) engine.setAuxSource (nullptr); engine.stop(); tape->proc.press (b16::Command::stop); MemoryBlock mb; tape->proc.getStateInformation (mb); xstudio::bridgeFolder ("B-16").getChildFile ("ultima sesion.b16").replaceWithData (mb.getData(), mb.getSize()); tape->desk.getStateInformation (mb); xstudio::bridgeFolder ("Consola 1604").getChildFile ("ultima sesion.mesa").replaceWithData (mb.getData(), mb.getSize()); tape->editor.reset(); tape->deskEditor.reset(); tape.reset();
}
// las pistas del Multipista (o, si esta vacio, los canales de Crear) pasan a la cinta
void MainComponent::sessionToTape()
{
    std::vector<std::pair<String, AudioBuffer<float>>> list; double rate = session.getSampleRate(); MouseCursor::showWaitCursor(); const auto& all = session.getState().tracks; const double len = session.getLengthSeconds();
    for (size_t i = 0; i < all.size() && list.size() < 16 && len > 0; ++i) if (! all[i].clips.empty() && ! all[i].mute) { auto b = session.renderTrackOffline ((int) i, 0.0, len, [] (double) { return true; }); if (b.getNumSamples() > 0) list.push_back ({ all[i].name, std::move (b) }); }
    if (list.empty())
    {
        std::set<int> chans; for (auto& sq : sequencer.getSequences()) for (auto& t : sq.tracks) if (! t.notes.empty()) chans.insert (t.program);
        for (int c : chans) { if (list.size() >= 16) break; sequencer.renderOnlyChannel = c; auto b = renderSequence (1); if (b.getNumSamples() > 0) list.push_back ({ "Canal " + String (c), std::move (b) }); } sequencer.renderOnlyChannel = -1; rate = sequencer.getSourceSampleRate();
    }
    MouseCursor::hideWaitCursor(); if (list.empty()) { AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "B-16", "No hay pistas en el Multipista ni notas en Crear.", {}, this); return; }
    tapeRoom().proc.loadBuffers (std::move (list), rate);
}
void MainComponent::tapeSelfTest()
{
    auto* m = machineProcessor(); int outs = 0; if (m != nullptr) for (int b = 1; b < m->getBusCount (false); ++b) outs += m->getBus (false, b)->isEnabled() ? 1 : 0; std::printf ("salidas separadas de la maquina: %d\n", outs); if (xs81 == nullptr) return;
    auto& t = tapeRoom(); t.linked = true; t.separate = outs > 1; t.first = 0; auto peak = std::make_shared<float> (0.0f);
    auto go = [this, peak] (int blocks, bool play) { AudioBuffer<float> out (2, 480); for (int i = 0; i < blocks; ++i) { if (play && i % 8 == 0) { static const int notes[8] { 36, 38, 42, 50, 45, 51, 54, 70 }; const int n = notes[i / 16 % 8]; auto e = i % 16 == 0 ? MidiMessage::noteOn (10, n, (uint8) 120) : MidiMessage::noteOff (10, n); e.setTimeStamp (Time::getMillisecondCounterHiRes() * 0.001); xs81->midi.addMessageToQueue (e); } out.clear(); xs81Aux.addTo (out, 480, 48000); *peak = jmax (*peak, out.getMagnitude (0, 480)); } };
    const std::vector<std::function<void()>> steps {
        [=, &t] { go (600, false); std::printf ("cable: %s\n", t.proc.wired() ? "si" : "no"); for (int k = 1; k <= jmax (1, outs); ++k) { t.desk.put ("tape" + String (k), 0); t.proc.put ("arm" + String (k), 1); } }, [=] { go (300, true); }, [=] { go (300, true); }, [=] { go (100, false); std::printf ("la maquina sola: pico %.3f\n", *peak); }, [=, &t] { t.proc.waitForSound (true); go (20, false); std::printf ("esperando: %d\n", (int) t.proc.isWaiting()); go (420, true); std::printf ("grabando: %d, pico %.3f\n", (int) t.proc.machine().recording(), *peak); t.proc.press (b16::Command::stop); go (60, false); }, [=] { go (5, false); },
        [=, &t] { String used; for (int k = 0; k < 16; ++k) { float top = 0; for (int64 i = 0; i < t.proc.machine().tape->end (k); i += 3) top = jmax (top, std::abs (t.proc.machine().tape->at (k, i))); used << (k + 1) << ":" << String (top, 2) << (t.desk.on ("tape" + String (k + 1)) ? "c " : " "); } std::printf ("nivel en cada pista (c = su canal escucha la cinta): %s\n", used.toRawUTF8()); t.proc.press (b16::Command::zero); go (100, false); *peak = 0; t.proc.press (b16::Command::play); go (150, false); std::printf ("la cinta suena por la consola: pico %.3f\n", *peak); t.linked = false; t.proc.eraseTape(); },
        // abrir la consola con la maquina sonando: tiene que seguir sonando, y el microfono estar cerrado
        [=, this, &t] { t.linked = false; showTape (true); std::printf ("consola abierta: maquina %d, por la consola %d, canal %d\n", t.feederIndex, (int) t.linked.load(), t.first.load() + 1); },
        [=, this, &t]
        {
            auto* aux = engine.getAuxSource(); Random r (7); AudioBuffer<float> hum (2, 480), out (2, 480);
            auto play = [&] (const char* what, bool notes, int size) { float top = 0; const auto t0 = Time::getMillisecondCounterHiRes(); for (int i = 0; i < 300; ++i) { for (int c = 0; c < 2; ++c) for (int k = 0; k < 480; ++k) hum.setSample (c, k, (r.nextFloat() - 0.5f) * 0.1f); if (notes && i % 8 == 0) { const int note = i % 32 < 16 ? 36 : 38; auto e = i % 16 == 0 ? MidiMessage::noteOn (10, note, (uint8) 120) : MidiMessage::noteOff (10, note); e.setTimeStamp (Time::getMillisecondCounterHiRes() * 0.001); xs81->midi.addMessageToQueue (e); } for (int at = 0; at < 480; at += size) { const float* in[2] { hum.getReadPointer (0, at), hum.getReadPointer (1, at) }; AudioBuffer<float> v (out.getArrayOfWritePointers(), 2, at, size); v.clear(); aux->takeInput (in, 2, size, 48000); aux->addTo (v, size, 48000); if (i > 100) top = jmax (top, v.getMagnitude (0, size)); } } std::printf ("%s: pico %.4f, procesador %.0f %%\n", what, top, (Time::getMillisecondCounterHiRes() - t0) / 30.0); };
            play ("consola, nadie toca", false, 480); std::printf ("cinta %d mute %d fader %.2f pan %.2f separadas %d\n", (int) t.desk.on ("tape1"), (int) t.desk.on ("mute1"), t.desk.value ("fad1"), t.desk.value ("pan1"), (int) t.separate.load()); t.linked = false; play ("XS-81 directa", true, 480); t.linked = true; play ("consola, suena la XS-81", true, 480); play ("consola, bloques de 96", true, 96); t.openMic (true); play ("consola, microfono abierto", false, 480); t.openMic (false);
        },
        [this, &t] { showMachine (3); std::printf ("de vuelta en la maquina: %d, consola suelta %d\n", visibleMachine(), t.feederIndex); showMachine (11); },
        // la Proteus recien instalada: prepara sus ondas y suena, directa y por la consola
        [=, this] { for (int i = 0; i < 1200 && roms[4]->proc->status().startsWith ("Preparando"); ++i) Thread::sleep (100); std::printf ("Proteus: %s\n", roms[4]->proc->status().toRawUTF8()); },
        [=, this, &t]
        {
            auto play = [&] (const char* what) { AudioBuffer<float> out (2, 480); float top = 0; for (int i = 0; i < 900; ++i) { if (i % 100 == 50) { auto e = MidiMessage::noteOn (1, 60 + i / 100, (uint8) 110); e.setTimeStamp (Time::getMillisecondCounterHiRes() * 0.001); roms[4]->midi.addMessageToQueue (e); } out.clear(); engine.getAuxSource()->addTo (out, 480, 48000); top = jmax (top, out.getMagnitude (0, 480)); } std::printf ("%s: pico %.3f\n", what, top); };
            t.linked = false; play ("Proteus directa"); showTape (true); std::printf ("consola: maquina %d, enchufada %d\n", t.feederIndex, (int) t.linked.load()); play ("Proteus por la consola");
        }, [] { JUCEApplication::getInstance()->systemRequestedQuit(); } };
    auto next = std::make_shared<std::function<void (size_t)>>(); *next = [steps, next] (size_t i) { if (i >= steps.size()) return; steps[i](); Timer::callAfterDelay (300, [next, i] { (*next) (i + 1); }); }; (*next) (0);
}
}
