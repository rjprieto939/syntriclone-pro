// ESTUDIO MIDI: todas las maquinas encendidas a la vez y conectadas por MIDI, como en un estudio. Una lleva el secuenciador (MPC3000, MPC60, XS-10,
// XS-12 o Kingston); su MIDI OUT toca a las demas, cada una en su canal, y lo que suenan entra por la entrada de sampleo de la que manda.
#include "app/MainComponent.h"
#include "app/MachineTabs.h"

namespace syntri
{
using namespace juce;

static const int kFirstChannel[14] { 13, 14, 10, 9, 6, 7, 8, 2, 11, 12, 15, 4, 3, 5 };
MainComponent::Studio::Studio() { for (int i = 0; i < N; ++i) { slots[(size_t) i].channel = kFirstChannel[i]; slots[(size_t) i].in.ensureSize (8192); } keys.reset (44100); for (auto& t : liveAt) t = 0; }

//============================================================ hilo de audio
void MainComponent::Studio::render (Slot& s, const AudioBuffer<float>* input, int n, double r)
{
    if (s.host != nullptr)
    {
        for (const auto e : s.in) s.host->midiFromHost (e.getMessage(), 2);
        if (input != nullptr) s.host->feedInput (input->getReadPointer (0), input->getReadPointer (1), n, r);
        s.host->renderAudio (s.host_->tmp.getWritePointer (0), s.host_->tmp.getWritePointer (1), n, r); s.in.clear(); s.host->popMidiOut (s.in, 0); return;
    }
    s.aux->render (s.in, input, n, r);
}
bool MainComponent::Studio::process (int front, AudioBuffer<float>& out, int n, double r)
{
    const SpinLock::ScopedTryLockType l (lock); if (! l.isLocked() || ! active.load() || n > bus.getNumSamples() || out.getNumChannels() < 1) return false;
    if (r != rate) { rate = r; keys.reset (r); } visible = front; const int M = master.load(); auto ready = [this, n] (int i) { auto& s = slots[(size_t) i]; return (s.host != nullptr && s.host_->tmp.getNumSamples() >= n) || (s.aux != nullptr && s.aux->proc != nullptr && s.aux->tmp.getNumSamples() >= n); };
    const float level = jmax (0.0001f, 1.0f); ignoreUnused (level);
    // lo que oye la entrada de sampleo: las otras maquinas (el bloque anterior) y, si se pide, el microfono
    toSample.clear (0, n); if (machinesIn.load()) for (int c = 0; c < 2; ++c) toSample.addFrom (c, 0, bus, c, 0, jmin (n, busLength));
    if (micIn.load() && mic != nullptr && micChannels > 0) for (int c = 0; c < 2; ++c) if (const auto* p = mic[jmin (c, micChannels - 1)]) toSample.addFrom (c, 0, p, n);
    mic = nullptr; micChannels = 0;
    auto collect = [this, n] (int i) { auto& s = slots[(size_t) i]; if (s.aux != nullptr && s.aux->midiIn != nullptr) { if (s.collectorRate != rate) { s.collectorRate = rate; s.aux->midiIn->reset (rate); } s.aux->midiIn->removeNextBlockOfMessages (s.in, n); } };
    const bool closing = close.exchange (false); const uint32 now = Time::getMillisecondCounter(); const int arm = armed.load();
    if (ready (M))
    {
        auto& m = slots[(size_t) M]; m.in.clear(); if (front == M) collect (M); { MidiBuffer& k = scratch; k.clear(); keys.removeNextBlockOfMessages (k, n); m.in.addEvents (k, 0, n, 0); }
        if (const int a = ask.exchange (0); a != 0) { const uint8 x[6] { 0xf0, 0x7d, 0x58, (uint8) (a > 0 ? 1 : 2), (uint8) (a > 0 ? a : -a - 1), 0xf7 }; m.in.addEvent (x, 6, 0); }
        render (m, &toSample, n, r);
        for (const auto e : m.in)
        {
            const auto x = e.getMessage(); const int ch = x.getChannel(); if (ch < 1) continue;
            for (int i = 0; i < N; ++i)
            {
                auto& s = slots[(size_t) i]; if (i == M || ! (s.on.load() || i == front) || ! ready (i)) continue;
                if (M == 1 ? i != arm : s.channel.load() != ch) continue;      // la XS-12 solo secuencia sus pads: tocan la maquina elegida
                if (x.isNoteOnOrOff())
                {
                    const auto k = (size_t) x.getNoteNumber();
                    if (i == front && i == arm) { if (x.isNoteOn()) { if (now - liveAt[k].load() < 150) { liveAt[k] = 0; dropped[k] = true; continue; } } else if (dropped[k]) { dropped[k] = false; continue; } }      // el eco de lo que se esta tocando: ya sono
                    s.held[k] = x.isNoteOn(); if (x.isNoteOn()) ++s.hits;
                }
                else if (! (x.isController() || x.isPitchWheel() || x.isChannelPressure() || x.isProgramChange())) continue;
                auto y = x; y.setChannel (i == 10 ? 16 : 1); s.fromMaster.addEvent (y, e.samplePosition);
            }
        }
        m.in.clear();
    }
    bus.clear (0, n); busLength = n; const AudioBuffer<float>* extra[N] {}; float gains[N] {}; int extras = 0;
    for (int i = 0; i < N; ++i)
    {
        auto& s = slots[(size_t) i]; if (i == M || ! (s.on.load() || i == front || s.release.load()) || ! ready (i)) { s.fromMaster.clear(); continue; }
        s.in.clear(); if (i == front) collect (i); if (! s.fromMaster.isEmpty()) { s.in.addEvents (s.fromMaster, 0, n, 0); s.fromMaster.clear(); }
        if (s.release.exchange (false) || closing) { const int c = i == 10 ? 16 : 1; for (int k = 0; k < 128; ++k) if (s.held[(size_t) k]) { s.in.addEvent (MidiMessage::noteOff (c, k), n - 1); s.held[(size_t) k] = false; } }
        render (s, nullptr, n, r); auto& v = s.host != nullptr ? s.host_->tmp : s.aux->tmp; const float g = s.level.load() * s.level.load() * 1.5625f; s.peak = jmax (s.peak.load() * 0.9f, v.getMagnitude (0, 0, n) * g);      // 0,8 = tal cual
        for (int c = 0; c < 2; ++c) bus.addFrom (c, 0, v, jmin (c, v.getNumChannels() - 1), 0, n, g); extra[extras] = &v; gains[extras++] = g;
    }
    if (closing) active = false;
    auto& m = slots[(size_t) M]; const bool ok = ready (M); const auto* mv = ! ok ? nullptr : m.host != nullptr ? &m.host_->tmp : &m.aux->tmp;
    if (mv != nullptr) m.peak = jmax (m.peak.load() * 0.9f, mv->getMagnitude (0, 0, n));
    if (auto* t = tapeLink.load(); t != nullptr && t->pass (mv != nullptr ? *mv : silence, m.aux != nullptr ? m.aux->proc : nullptr, out, n, r, extra, gains, extras)) return true;
    for (int c = 0; c < jmin (2, out.getNumChannels()); ++c) { if (mv != nullptr) out.addFrom (c, 0, *mv, jmin (c, mv->getNumChannels() - 1), 0, n); out.addFrom (c, 0, bus, c, 0, n); }
    return true;
}
// hilo MIDI: lo que se toca en la maquina elegida entra ademas en el secuenciador, por su canal
void MainComponent::Studio::live (const MidiMessage& m)
{
    const int f = visible.load(); if (! active.load() || f < 0 || f == master.load() || armed.load() != f || master.load() == 1) return;
    if (! (m.isNoteOnOrOff() || m.isController() || m.isPitchWheel() || m.isChannelPressure())) return;
    auto x = m; x.setChannel (slots[(size_t) f].channel.load()); if (m.isNoteOn()) liveAt[(size_t) m.getNoteNumber()] = jmax (1u, Time::getMillisecondCounter()); keys.addMessageToQueue (x);
}
bool MainComponent::Studio::takeInput (int index, const float* const* in, int channels) { if (! active.load()) return false; if (index == visible.load() || visible.load() < 0) { mic = in; micChannels = in != nullptr ? channels : 0; } return true; }

//============================================================ hilo de mensajes
MainComponent::Studio& MainComponent::studio()
{
    if (studio_ == nullptr)
    {
        studio_ = std::make_unique<Studio>(); auto& s = *studio_; s.slots[1].aux = &xs12Aux; s.slots[2].aux = &mpcAux; s.slots[3].aux = &xs81Aux; s.slots[4].aux = &xs50Aux; s.slots[5].aux = &xs01Aux; s.slots[6].aux = &kingAux; s.slots[0].host_ = &asrAux;
        const auto v = StringArray::fromTokens (props->getUserSettings()->getValue ("estudioMidi"), ";", ""); if (v.size() == Studio::N + 1) { s.master = jlimit (0, 13, v[0].getIntValue()); for (int i = 0; i < Studio::N; ++i) { const auto p = StringArray::fromTokens (v[i + 1], ",", ""); if (p.size() == 2) { s.slots[(size_t) i].channel = jlimit (1, 16, p[0].getIntValue()); s.slots[(size_t) i].level = jlimit (0.0f, 1.0f, p[1].getFloatValue()); } } }
        studioLink = studio_.get();
    }
    return *studio_;
}
void MainComponent::saveStudio()
{
    if (studio_ == nullptr) return; StringArray v { String (studio_->master.load()) }; for (auto& s : studio_->slots) v.add (String (s.channel.load()) + "," + String (s.level.load(), 3)); props->getUserSettings()->setValue ("estudioMidi", v.joinIntoString (";"));
}
// las salas creadas se conectan solas; la que falta se abre un momento para que arranque su sistema
void MainComponent::studioConnect()
{
    if (studio_ == nullptr) return; const SpinLock::ScopedLockType l (studio_->lock); studio_->slots[0].host = asrHost != nullptr ? asrHost.get() : nullptr; for (int i = 0; i < romwaves::kMachines; ++i) studio_->slots[(size_t) (7 + i)].aux = roms[(size_t) i] != nullptr ? &roms[(size_t) i]->aux : nullptr;
}
bool MainComponent::studioHas (int i) const { if (studio_ == nullptr) return false; const auto& s = studio_->slots[(size_t) i]; return i == 0 ? asrHost != nullptr && asrRoom != nullptr : s.aux != nullptr && s.aux->proc != nullptr; }
void MainComponent::studioWake (int i)
{
    const auto on = [this, i] { if (i == 0 && asrHost != nullptr && ! asrHost->isPoweredOn() && asrHost->roms().complete()) asrHost->powerOn(); };      // la XS-10 espera a su boton POWER
    studio(); studioConnect(); if (studioHas (i)) { on(); return; } const int was = visibleMachine(); showMachine (i); studioConnect(); if (was >= 0 && was != i) { if (was == 14 || was == 15) showTape (was == 15, tape->both); else showMachine (was); }
    on();
}
void MainComponent::studioTurn (bool b)
{
    auto& s = studio(); if (b == s.active.load()) return; if (! b) { s.close = true; s.armed = -1; if (visibleMachine() < 0) s.active = false; if (machineTabs != nullptr) machineTabs->studio (false); return; }
    if (const int v = visibleMachine(); v == 0 || v == 1 || v == 2 || v == 6 || v == 10) s.master = v; studioWake (s.master.load()); s.keys.reset (jmax (8000.0, s.rate)); s.visible = visibleMachine(); s.active = true; if (machineTabs != nullptr) machineTabs->studio (true); saveStudio();
}
void MainComponent::studioMachine (int i, bool on)
{
    auto& s = studio(); if (on) { studioTurn (true); studioWake (i); } else { if (s.armed.load() == i) s.armed = -1; s.slots[(size_t) i].release = true; } s.slots[(size_t) i].on = on;
}
// deja el secuenciador listo para grabar esa maquina: su pista, su canal, y el teclado tocandola
String MainComponent::studioRecordOn (int i)
{
    auto& s = studio(); studioTurn (true); const int M = s.master.load(); if (i == M) { s.armed = -1; showMachine (M); if (M == 2) s.ask = -1 + xstudio::TrackSetter::Drums; else if (M == 10) if (auto* p = dynamic_cast<Mpc60Processor*> (roms[3]->proc.get())) p->prepareTrack (xstudio::TrackSetter::Drums); return "Tocas " + String (machineTabs->names[M]) + ": graba sus propios sonidos"; }
    studioMachine (i, true); const int ch = s.slots[(size_t) i].channel.load(); s.armed = i; showMachine (i); const String name (machineTabs->names[i]);
    if (M == 2) s.ask = ch; else if (M == 10) { if (auto* p = dynamic_cast<Mpc60Processor*> (roms[3]->proc.get())) p->prepareTrack (ch); }
    else if (M == 6) { const int t = king->proc.midiTrack (ch, name); return t < 0 ? String ("La Kingston no tiene ningun canal libre: vacia uno") : name + " en el canal " + String (t + 1) + " de la Kingston. Pulsa GRABAR y toca"; }
    else if (M == 1) return "La XS-12 graba sus pads: ahora tocan " + name + ". Para tener su sonido dentro, usa SAMPLEAR";
    else if (M == 0) return asrMidiTrack (ch, name);
    return name + " por el canal " + String (ch) + ": preparo su pista. Elige el sonido, pulsa GRABAR y toca";
}
// la XS-10 graba lo que entra por MIDI en la pista del instrumento elegido y lo manda por el canal de ese instrumento: se le crea uno vacio con ese canal, con las teclas de su panel
struct MainComponent::AsrSetter : private Thread
{
    asr10::Asr10Host& h; int channel; std::array<int, 17>& tracks; std::atomic<bool>& ok; std::function<void (String)> tell;
    AsrSetter (asr10::Asr10Host& a, int c, std::array<int, 17>& t, std::atomic<bool>& done, std::function<void (String)> f) : Thread ("Pista XS-10"), h (a), channel (c), tracks (t), ok (done), tell (std::move (f)) { ok = false; startThread(); }
    ~AsrSetter() override { stopThread (3000); }
    bool busy() const { return isThreadRunning(); }
    static int button (int i) { static constexpr int b[8] { 0x02, 0x08, 0x0e, 0x14, 0x04, 0x22, 0x1c, 0x16 }; return b[jlimit (1, 8, i) - 1]; }
    String screen() const { return String (h.panel().screenText()).upToFirstOccurrenceOf ("\n", false, false).trim(); }
    void press (int c, int settle = 260) { if (threadShouldExit()) return; const auto was = screen(); h.button (c, true); wait (90); h.button (c, false); for (int i = 0; i < settle / 20 && screen() == was; ++i) wait (20); wait (60); }
    bool find (const String& s) { for (int i = 0; i < 60 && ! threadShouldExit(); ++i) { if (screen().startsWith (s)) return true; press (0x11); } return false; }
    bool value (const String& s, int want) { for (int i = 0; i < 40 && ! threadShouldExit(); ++i) { const int v = screen().fromFirstOccurrenceOf ("=", false, false).getIntValue(); if (v == want) return true; press (v < want ? 0x0a : 0x0b); } ignoreUnused (s); return false; }
    void run() override
    {
        for (int i = 0; i < 1800 && ! h.isRunning(); ++i) if (wait (50); threadShouldExit()) return; for (int i = 0; i < 1800 && (screen().isEmpty() || screen().containsIgnoreCase ("PLEASE") || screen().containsIgnoreCase ("LOADING") || screen().containsIgnoreCase ("ENSONIQ")); ++i) if (wait (50); threadShouldExit()) return;
        int& t = tracks[(size_t) channel]; if (t > 0) { press (button (t)); press (0x05); press (0x0f); if (! find ("MIDI OUT CHANNEL") || screen().fromFirstOccurrenceOf ("=", false, false).getIntValue() != channel) t = 0; }      // si se apago o se abrio otro proyecto, se crea de nuevo
        if (t > 0) { ok = true; tell ("XS-10: pista " + String (t) + " elegida (canal " + String (channel) + "). Pulsa GRABAR y toca"); return; }
        press (0x21); press (0x05); press (0x1b); if (! find ("TRANSMIT ON")) { fail(); return; } if (! screen().contains ("INST")) press (0x0a);
        press (0x06); press (0x0f); for (int i = 0; i < 12 && ! screen().startsWith ("CREATE NEW"); ++i) press (0x0b); if (! screen().startsWith ("CREATE NEW")) { fail(); return; }
        press (0x23, 600); const auto s = screen(); if (! s.startsWith ("SELECT UNUSED")) { tell ("XS-10: sus 8 pistas ya tienen instrumento. Borra uno para tocar otra maquina"); return; }
        const int n = jlimit (1, 8, s.fromFirstOccurrenceOf ("=", false, false).getIntValue()); press (0x23, 1200); wait (700); press (button (n)); wait (250); press (0x05); press (0x0f);
        if (! find ("MIDI OUT CHANNEL") || ! value ("MIDI OUT CHANNEL", channel)) { fail(); return; }
        t = n; ok = true; tell ("XS-10: pista " + String (n) + " lista por el canal " + String (channel) + ". Pulsa GRABAR y toca");
    }
    void fail() { tell ("No pude preparar la pista de la XS-10: esta en otra pantalla (" + screen() + "). Vuelve a probar"); }
};
String MainComponent::asrMidiTrack (int ch, const String& name)
{
    if (asrSetter != nullptr && asrSetter->busy()) return "La XS-10 aun esta preparando la pista anterior"; asrSetter = std::make_shared<AsrSetter> (*asrHost, ch, asrTracks, asrReady, [this] (String s) { const ScopedLock l (studioTextLock); studioText = s; });
    return name + " por el canal " + String (ch) + ": la XS-10 prepara su pista (unos segundos)";
}
// 0 parar, 1 tocar, 2 grabar, 3 sobregrabar: los botones de la maquina que manda
void MainComponent::studioTransport (int what)
{
    auto& s = studio(); const int M = s.master.load(); if (! studioHas (M)) return;
    if (M == 2) { s.ask = -1 - what; if (! s.active.load()) { const uint8 x[6] { 0xf0, 0x7d, 0x58, 2, (uint8) what, 0xf7 }; MidiMessage m (x, 6, Time::getMillisecondCounterHiRes() * 0.001); mpc->midi.addMessageToQueue (m); } }
    else if (M == 10) { if (auto* p = dynamic_cast<Mpc60Processor*> (roms[3]->proc.get())) p->prepareTrack (-what); }
    else if (M == 6) { auto& k = king->proc; if (what == 0) k.stop(); else if (what >= 2) k.record (what == 2); else { if (k.recording()) k.toggleRecord(); if (! k.playing()) k.play(); } }
    else if (M == 1) xs12->proc.transport (what != 0, what >= 2);
    else if (M == 0) { auto* h = asrHost.get(); const int k = what == 0 ? 0x17 : 0x1d; if (what >= 2) h->button (0x03, true); Timer::callAfterDelay (120, [h, k] { h->button (k, true); }); Timer::callAfterDelay (240, [h, k, what] { h->button (k, false); if (what >= 2) h->button (0x03, false); });
        if (what == 0) for (int ms : { 1100, 1200 }) Timer::callAfterDelay (ms, [h, ms, this] { if (ms == 1200) h->button (0x23, false); else if (studioLink.load() != nullptr && String (h->panel().screenText()).contains ("KEEP")) h->button (0x23, true); }); }      // guarda lo grabado

}

//============================================================ la ventana
struct MainComponent::StudioPanel : public Component, private Timer
{
    MainComponent& o; TextButton power, rec { "GRABAR" }, over { "OVERDUB" }, stop { "PARAR" }, play { "TOCAR" }, sample { "SAMPLEAR EN LA XS-12" }; ToggleButton fromMachines { "las otras maquinas" }, fromMic { "microfono / linea" }; ComboBox master; Label info; String text;
    static constexpr int kSeq[5] { 2, 10, 0, 1, 6 };
    struct Row : public Component { ToggleButton on; ComboBox ch; Slider vol { Slider::LinearHorizontal, Slider::NoTextBox }; TextButton use, see { "VER" }; int i = 0; float peak = 0; bool isMaster = false; Colour c;
        void paint (Graphics& g) override { auto r = getLocalBounds().toFloat().reduced (0, 1); g.setColour (c.withAlpha (isMaster ? 0.30f : 0.10f)); g.fillRoundedRectangle (r, 4); g.setColour (c); g.fillRoundedRectangle (r.withWidth (4), 2); const auto m = Rectangle<float> (342, r.getCentreY() - 4, 60, 8); g.setColour (Colour (0xff101114)); g.fillRoundedRectangle (m, 2); g.setColour (Colour (0xff52c234)); g.fillRoundedRectangle (m.withWidth (60 * jlimit (0.0f, 1.0f, std::sqrt (peak))), 2); }
        void resized() override { on.setBounds (10, 2, 150, getHeight() - 4); ch.setBounds (162, 4, 86, getHeight() - 8); vol.setBounds (252, 2, 86, getHeight() - 4); use.setBounds (410, 3, 160, getHeight() - 6); see.setBounds (574, 3, 50, getHeight() - 6); } };
    std::array<Row, Studio::N> rows;
    explicit StudioPanel (MainComponent& m) : o (m)
    {
        auto& s = o.studio(); for (auto* c : std::initializer_list<Component*> { &power, &rec, &over, &stop, &play, &sample, &fromMachines, &fromMic, &master, &info }) { addAndMakeVisible (c); c->setWantsKeyboardFocus (false); }
        for (int k = 0; k < 5; ++k) master.addItem (o.machineTabs->names[kSeq[k]], kSeq[k] + 1); master.setSelectedId (s.master.load() + 1, dontSendNotification); master.setTooltip ("La maquina cuyo secuenciador graba y toca a todas las demas");
        master.onChange = [this] { auto& t = o.studio(); const int m2 = master.getSelectedId() - 1; if (m2 < 0 || m2 == t.master.load()) return; t.armed = -1; for (auto& q : t.slots) q.release = true; const bool on = t.active.load(); if (on) o.studioWake (m2); t.slots[(size_t) m2].on = false; t.master = m2; o.saveStudio(); text = String (o.machineTabs->names[m2]) + " lleva el secuenciador"; };
        power.onClick = [this] { o.studioTurn (! o.studio().active.load()); master.setSelectedId (o.studio().master.load() + 1, dontSendNotification); text = o.studio().active.load() ? "Enciende las maquinas que quieras: suenan todas a la vez" : "Estudio apagado: cada maquina va por su cuenta"; };
        rec.onClick = [this] { o.studioTurn (true); o.studioTransport (2); }; over.onClick = [this] { o.studioTurn (true); o.studioTransport (3); }; stop.onClick = [this] { o.studioTransport (0); }; play.onClick = [this] { o.studioTransport (1); };
        rec.setTooltip ("Graba la pista elegida desde el principio (borra lo que tenia)"); over.setTooltip ("Graba encima, sin borrar lo que ya esta"); rec.setColour (TextButton::buttonColourId, Colour (0xff9c2620)); over.setColour (TextButton::buttonColourId, Colour (0xff6e2a26));
        fromMachines.setToggleState (s.machinesIn, dontSendNotification); fromMachines.onClick = [this] { o.studio().machinesIn = fromMachines.getToggleState(); }; fromMic.setToggleState (s.micIn, dontSendNotification); fromMic.onClick = [this] { o.studio().micIn = fromMic.getToggleState(); };
        sample.onClick = [this] { auto& p = o.xs12->proc; if (p.sampling()) { p.sampleToPad (0); return; } PopupMenu m2; m2.addSectionHeader ("Al pad del banco " + String::charToString (juce_wchar ('A' + p.currentBank()))); for (int i = 0; i < 8; ++i) m2.addItem ("Pad " + String (i + 1), [this, i] { o.xs12->proc.sampleToPad (i); }); m2.showMenuAsync (PopupMenu::Options().withTargetComponent (sample)); };
        info.setFont (FontOptions (13.0f)); info.setColour (Label::textColourId, Colour (0xffe8d9a8)); info.setMinimumHorizontalScale (0.7f);
        for (int i = 0; i < Studio::N; ++i)
        {
            auto& r = rows[(size_t) i]; r.i = i; r.c = Colour (o.machineTabs->cols[i]); addAndMakeVisible (r); for (auto* c : std::initializer_list<Component*> { &r.on, &r.ch, &r.vol, &r.use, &r.see }) { r.addAndMakeVisible (c); c->setWantsKeyboardFocus (false); }
            r.on.setButtonText (o.machineTabs->names[i]); r.on.onClick = [this, i] { o.studioMachine (i, rows[(size_t) i].on.getToggleState()); text = rows[(size_t) i].on.getToggleState() ? String (o.machineTabs->names[i]) + " encendida y conectada" : String (o.machineTabs->names[i]) + " desconectada"; };
            for (int c = 1; c <= 16; ++c) r.ch.addItem ("Canal " + String (c), c); r.ch.setSelectedId (s.slots[(size_t) i].channel, dontSendNotification); r.ch.onChange = [this, i] { auto& q = o.studio().slots[(size_t) i]; q.release = true; q.channel = rows[(size_t) i].ch.getSelectedId(); o.saveStudio(); };
            r.vol.setRange (0, 1); r.vol.setValue (s.slots[(size_t) i].level, dontSendNotification); r.vol.setDoubleClickReturnValue (true, 0.8); r.vol.onValueChange = [this, i] { o.studio().slots[(size_t) i].level = (float) rows[(size_t) i].vol.getValue(); }; r.vol.onDragEnd = [this] { o.saveStudio(); };
            r.use.onClick = [this, i] { text = o.studioRecordOn (i); }; r.use.setTooltip ("Abre la maquina, prepara su pista en el secuenciador y el teclado pasa a tocarla"); r.see.onClick = [this, i] { o.showMachine (i); };
        }
        text = o.studio().active.load() ? "Estudio encendido" : "1. Enciende el estudio.  2. Pulsa TOCAR Y GRABAR en una maquina.  3. GRABAR y toca"; setSize (644, 118 + Studio::N * 28 + 34); startTimerHz (12); timerCallback();
    }
    void timerCallback() override
    {
        auto& s = o.studio(); const bool on = s.active.load(); const int M = s.master.load(); power.setButtonText (on ? "ESTUDIO MIDI: ENCENDIDO" : "ENCENDER EL ESTUDIO MIDI"); power.setColour (TextButton::buttonColourId, Colour (on ? 0xff2f7d3a : 0xff3a3d44));
        for (int i = 0; i < Studio::N; ++i)
        {
            auto& r = rows[(size_t) i]; auto& q = s.slots[(size_t) i]; const bool m = i == M; r.isMaster = m; r.on.setToggleState (m ? on : q.on.load(), dontSendNotification); r.on.setEnabled (! m); r.ch.setVisible (! m); r.vol.setVisible (! m); const bool arm = m ? on && s.armed.load() < 0 : s.armed.load() == i; r.use.setButtonText (m ? "TOCAR SUS SONIDOS" : arm ? "LISTA PARA GRABAR" : "TOCAR Y GRABAR"); r.use.setColour (TextButton::buttonColourId, Colour (arm ? 0xff9c2620 : 0xff33363d)); r.peak = on ? q.peak.load() : 0; r.repaint();
        }
        sample.setVisible (M == 1 && o.studioHas (1)); if (sample.isVisible()) { o.xs12->proc.pollCapture(); sample.setButtonText (o.xs12->proc.sampling() ? "PARAR DE SAMPLEAR" : "SAMPLEAR A UN PAD..."); }
        { const ScopedLock l (o.studioTextLock); if (o.studioText.isNotEmpty()) { text = o.studioText; o.studioText.clear(); } } info.setText (text, dontSendNotification);
    }
    void paint (Graphics& g) override { g.fillAll (Colour (0xff1b1d22)); g.setColour (Colour (0xffb9bec8)); g.setFont (FontOptions (12.5f, Font::bold)); g.drawText ("SECUENCIADOR", 10, 42, 100, 26, Justification::centredLeft); g.drawText ("SAMPLEA", 10, 76, 70, 26, Justification::centredLeft); }
    void resized() override
    {
        power.setBounds (10, 8, getWidth() - 20, 28); master.setBounds (112, 42, 150, 26); int x = 272; for (auto* b : { &rec, &over, &stop, &play }) { b->setBounds (x, 42, 88, 26); x += 92; } fromMachines.setBounds (112, 76, 150, 26); fromMic.setBounds (268, 76, 140, 26); sample.setBounds (414, 76, 220, 26);
        for (int i = 0; i < Studio::N; ++i) rows[(size_t) i].setBounds (10, 110 + i * 28, getWidth() - 20, 28); info.setBounds (6, 114 + Studio::N * 28, getWidth() - 12, 30);
    }
};
void MainComponent::showStudio()
{
    ensureMachineTabs(); studio(); if (studioWindow != nullptr) { studioWindow->setVisible (! studioWindow->isVisible()); if (studioWindow->isVisible()) studioWindow->toFront (false); return; }
    struct Window : DocumentWindow { Window() : DocumentWindow ("ESTUDIO MIDI", Colour (0xff24262c), DocumentWindow::closeButton) { setUsingNativeTitleBar (false); setTitleBarHeight (24); setAlwaysOnTop (true); setWantsKeyboardFocus (false); } void closeButtonPressed() override { setVisible (false); } };
    auto w = std::make_unique<Window>(); w->setContentOwned (new StudioPanel (*this), true); const auto b = getScreenBounds(); w->setTopLeftPosition (jmax (b.getX(), b.getRight() - w->getWidth() - 24), b.getY() + 130); w->setVisible (true); studioWindow = std::move (w);
}
void MainComponent::closeStudio() { asrSetter.reset(); studioWindow.reset(); saveStudio(); studioLink = nullptr; if (studio_ != nullptr) { const SpinLock::ScopedLockType l (studio_->lock); studio_->active = false; } }

//============================================================ prueba sin tarjeta de sonido (XSTUDIO_STUDIO_TEST = pestana de la que manda): graba una frase de otra maquina en su secuenciador y la vuelve a tocar
void MainComponent::studioSelfTest()
{
    struct Pump : Thread { MainComponent& o; std::atomic<double> used { 0 }; std::atomic<int> blocks { 0 }; std::atomic<float> top { 0 }, rec { 0 }; explicit Pump (MainComponent& m) : Thread ("audio"), o (m) {} ~Pump() override { stopThread (3000); }
        void run() override { AudioBuffer<float> b (2, 480); double next = Time::getMillisecondCounterHiRes(); while (! threadShouldExit()) { b.clear(); const double t = Time::getMillisecondCounterHiRes(); if (auto* a = o.engine.getAuxSource()) { a->takeInput (nullptr, 0, 480, 48000); a->addTo (b, 480, 48000); } used = used.load() + Time::getMillisecondCounterHiRes() - t; ++blocks; if (const auto* q = o.roms[3] != nullptr ? dynamic_cast<Mpc60Processor*> (o.roms[3]->proc.get()) : nullptr) rec = jmax (rec.load(), std::abs (q->m.input)); top = jmax (top.load(), b.getMagnitude (0, 480)); next += 10; const double w = next - Time::getMillisecondCounterHiRes(); if (w > 0) wait ((int) w); else if (w < -200) next = Time::getMillisecondCounterHiRes(); } } };
    struct Test : Timer
    {
        MainComponent& o; Pump pump; int M, G, step = 0, wait = 0; double at = 0;
        Test (MainComponent& m, int master, int guest) : o (m), pump (m), M (master), G (guest) { if (M == 0) o.studioWake (0); o.showMachine (M); pump.startThread (Thread::Priority::highest); startTimer (100); }
        String line (int l) { if (M == 10) return dynamic_cast<Mpc60Processor*> (o.roms[3]->proc.get())->m.text (l); return {}; }
        void note (int n, bool on) { o.injectMidiForTests (on ? MidiMessage::noteOn (1, n, (uint8) 100) : MidiMessage::noteOff (1, n)); }
        void say (const char* s) { std::printf ("[%6.1f] %s\n", at, s); std::fflush (stdout); }
        void state (const char* s) { auto& q = o.studio().slots[(size_t) G]; std::printf ("[%6.1f] %s: notas que le llegan %d, nivel %.3f, salida %.3f, audio %.0f%%\n", at, s, q.hits.exchange (0), q.peak.load(), pump.top.exchange (0), 100 * pump.used.exchange (0) / jmax (1, pump.blocks.exchange (0)) / 10); if (M == 10) std::printf ("     entrada REC IN %.3f\n", pump.rec.exchange (0)); { const ScopedLock sl (o.studioTextLock); if (o.studioText.isNotEmpty()) std::printf ("     %s\n", o.studioText.toRawUTF8()); } if (M == 0) std::printf ("     [%s]\n", o.asrHost->panel().screenText().c_str()); if (M == 10) for (int l = 0; l < 6; ++l) std::printf ("     |%s|\n", line (l).toRawUTF8()); std::fflush (stdout); }
        void timerCallback() override
        {
            at += 0.1; if (--wait > 0) return;
            switch (step++)
            {
                case 0: { const bool ok = M == 10 ? line (0).contains ("Play/Record") : at > (M == 0 ? 100 : 45); if (! ok && at < 120) { --step; return; } state ("arrancada"); std::printf ("%s\n", o.studioRecordOn (G).toRawUTF8()); wait = M == 0 ? 350 : 150; break; }
                case 1: state ("pista preparada"); if (M == 10 && G == 10) { step = 30; wait = 1; break; } if (M == 2 && G == 2) { step = 40; wait = 1; break; } note (60, true); wait = 5; break; case 2: note (60, false); wait = 10; break; case 3: state ("tocando sin grabar"); if (M == 1) { auto& p = o.xs12->proc; o.showMachine (G); p.sampleToPad (0); note (60, true); step = 20; wait = 12; break; } o.studioTransport (2); wait = 28; break;
                case 30: case 33: o.injectMidiForTests (MidiMessage::noteOn (10, 36, (uint8) 100)); wait = 4; break; case 31: case 34: { auto* q = dynamic_cast<Mpc60Processor*> (o.roms[3]->proc.get()); std::printf ("BANK 2 %d: la nota 36 del controlador toca la %d, salida %.3f\n", (int) q->m.led (10), q->played (36), pump.top.exchange (0)); o.injectMidiForTests (MidiMessage::noteOff (10, 36)); q->press (0x5c, true); wait = 3; break; }
                case 32: case 35: dynamic_cast<Mpc60Processor*> (o.roms[3]->proc.get())->press (0x5c, false); wait = 6; if (step == 36) step = 17; break;
                case 40: case 41: case 42: case 43: case 44: case 45: pump.top = 0; o.injectMidiForTests (MidiMessage::noteOn (10, step - 5, (uint8) 110)); wait = 4; { const int n = step - 5; Timer::callAfterDelay (350, [this, n] { std::printf ("pad %d de la MPC3000: %.3f\n", n - 35, pump.top.load()); o.injectMidiForTests (MidiMessage::noteOff (10, n)); }); } if (step == 46) { step = 50; wait = 10; } break;
                case 50: { static MemoryBlock mb; o.mpc->plugin->getStateInformation (mb); std::printf ("proyecto MPC3000: %d bytes\n", (int) mb.getSize()); o.mpc->plugin->setStateInformation (mb.getData(), (int) mb.getSize()); wait = 40; break; } case 51: pump.top = 0; o.injectMidiForTests (MidiMessage::noteOn (10, 37, (uint8) 110)); wait = 4; break; case 52: std::printf ("abierto y suena: %.3f\n", pump.top.load()); step = 17; break;
                case 20: note (60, false); wait = 40; break; case 21: o.xs12->proc.pollCapture(); std::printf ("estado %s\n", o.xs12->proc.status().toRawUTF8()); wait = 30; break; case 22: o.xs12->proc.pollCapture(); o.showMachine (1); o.studio().armed = 7; state ("muestra"); std::printf ("pad 1: %s\n", o.xs12->proc.importedName (0).toRawUTF8()); wait = 5; break;
                case 23: note (36, true); wait = 5; break; case 24: note (36, false); wait = 5; break; case 25: std::printf ("XS-12 al tocar su pad: %.3f\n", o.studio().slots[1].peak.load()); state ("su pad"); { MemoryBlock mb; o.xs12->proc.getStateInformation (mb); std::printf ("proyecto XS-12: %d bytes\n", (int) mb.getSize()); o.xs12->proc.restorePad (0); std::printf ("quitada: '%s'\n", o.xs12->proc.importedName (0).toRawUTF8()); o.xs12->proc.setStateInformation (mb.getData(), (int) mb.getSize()); std::printf ("abierto: '%s'\n", o.xs12->proc.importedName (0).toRawUTF8()); } step = 17; break;
                case 4: case 6: case 8: case 10: note (56 + step, true); wait = 3; break; case 5: case 7: case 9: case 11: note (55 + step, false); wait = 3; break;
                case 12: state ("grabando"); wait = 5; break; case 13: o.studioTransport (0); wait = 25; break; case 14: state ("parada"); wait = 5; break; case 15: o.studioTransport (1); wait = 60; break; case 16: state ("tocando lo grabado"); o.studioTransport (0); wait = 20; break;
                case 17: o.studioTurn (false); wait = 10; break; case 18: state ("estudio apagado"); if (const auto f = SystemStats::getEnvironmentVariable ("XSTUDIO_SNAPSHOTS", {}); f.isNotEmpty()) { o.showStudio(); o.studioWindow->setVisible (true); FileOutputStream os (File (f).getChildFile ("estudio.png")); os.setPosition (0); os.truncate(); PNGImageFormat().writeImageToStream (o.studioWindow->createComponentSnapshot (o.studioWindow->getLocalBounds()), os); FileOutputStream o2 (File (f).getChildFile ("sala.png")); o2.setPosition (0); o2.truncate(); PNGImageFormat().writeImageToStream (o.createComponentSnapshot (o.getLocalBounds()), o2); } break;
                default: stopTimer(); pump.stopThread (3000); JUCEApplicationBase::quit(); break;
            }
        }
    };
    const auto v = StringArray::fromTokens (SystemStats::getEnvironmentVariable ("XSTUDIO_STUDIO_TEST", {}), ",", ""); static std::unique_ptr<Test> t; t = std::make_unique<Test> (*this, v[0].getIntValue(), v.size() > 1 ? v[1].getIntValue() : 7); struct Drop : DeletedAtShutdown { std::unique_ptr<Test>& p; explicit Drop (std::unique_ptr<Test>& q) : p (q) {} ~Drop() override { p.reset(); } }; ignoreUnused (new Drop (t));
}
}
