// ESTUDIO MIDI: todas las maquinas encendidas a la vez y conectadas por MIDI, como en un estudio. Una lleva el secuenciador (MPC3000, MPC60, XS-10,
// XS-12 o Kingston); su MIDI OUT toca a las demas, cada una en su canal, y lo que suenan entra por la entrada de sampleo de la que manda.
#include "app/MainComponent.h"
#include "app/MachineTabs.h"

namespace syntri
{
using namespace juce;

static const int kFirstChannel[19] { 13, 14, 10, 9, 6, 7, 8, 2, 11, 12, 15, 4, 3, 5, 1, 16, 1, 16, 10 };      // hay 16 canales: la Emulator III comparte el 1 con la Planet Phatt y la II el 16 con la Triton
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
    const bool screen = &s == &slots[2]; if (screen && wantLcd.exchange (false)) { const uint8 x[6] { 0xf0, 0x7d, 0x58, 6, (uint8) (freshLcd.exchange (false) ? 1 : 0), 0xf7 }; s.in.addEvent (x, 6, 0); }
    s.aux->render (s.in, input, n, r);
    if (screen) for (const auto e : s.in) if (e.numBytes == (int) lcdData.size() && e.data[1] == 0x7d && e.data[3] == 5) { const SpinLock::ScopedTryLockType l (lcdLock); if (l.isLocked()) { std::memcpy (lcdData.data(), e.data, lcdData.size()); ++lcdSerial; } }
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
        auto& m = slots[(size_t) M]; m.in.clear();
        if (front == M)
        {
            // en su panel: con una pista que toca otra maquina, el controlador entero (pads tambien) toca solo esa; si no, los sonidos propios
            collect (M); const int t = trackChannel.load(); if (t > 0 && M != 0 && ! m.in.isEmpty()) { scratch.clear(); for (const auto e : m.in) { auto x = e.getMessage(); if (x.getChannel() > 0) x.setChannel (t); scratch.addEvent (x, e.samplePosition); } m.in.swapWith (scratch); }
        } { MidiBuffer& k = scratch; k.clear(); keys.removeNextBlockOfMessages (k, n); m.in.addEvents (k, 0, n, 0); }
        if (M == 2 && --hello < 0) { hello = 200; const uint8 x[6] { 0xf0, 0x7d, 0x58, 4, 0, 0xf7 }; m.in.addEvent (x, 6, 0); }
        if (const int a = ask.exchange (0); a != 0) { const uint8 x[6] { 0xf0, 0x7d, 0x58, (uint8) (a > 0 ? 1 : 2), (uint8) (a > 0 ? a : -a - 1), 0xf7 }; m.in.addEvent (x, 6, 0); }
        render (m, &toSample, n, r);
        for (const auto e : m.in)
        {
            if (e.numBytes == 6 && e.data[0] == 0xf0 && e.data[1] == 0x7d && e.data[2] == 0x58 && e.data[3] == 3) { trackChannel = e.data[4]; continue; }      // la MPC3000 cuenta que pista tiene puesta
            if (e.numBytes > 256) continue; const auto x = e.getMessage(); const int ch = x.getChannel(); if (ch < 1) continue;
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
    bus.clear (0, n); busLength = n; const AudioBuffer<float>* extra[N] {}; float gains[N] {}; int ids[N] {}, extras = 0;
    for (int i = 0; i < N; ++i)
    {
        auto& s = slots[(size_t) i]; if (i == M || ! (s.on.load() || i == front || s.release.load()) || ! ready (i)) { s.fromMaster.clear(); continue; }
        s.in.clear(); if (i == front) collect (i); if (! s.fromMaster.isEmpty()) { s.in.addEvents (s.fromMaster, 0, n, 0); s.fromMaster.clear(); }
        if (s.release.exchange (false) || closing) { const int c = i == 10 ? 16 : 1; for (int k = 0; k < 128; ++k) if (s.held[(size_t) k]) { s.in.addEvent (MidiMessage::noteOff (c, k), n - 1); s.held[(size_t) k] = false; } }
        render (s, nullptr, n, r); auto& v = s.host != nullptr ? s.host_->tmp : s.aux->tmp; const float g = s.level.load() * s.level.load() * 1.5625f; s.peak = jmax (s.peak.load() * 0.9f, v.getMagnitude (0, 0, n) * g);      // 0,8 = tal cual
        for (int c = 0; c < 2; ++c) bus.addFrom (c, 0, v, jmin (c, v.getNumChannels() - 1), 0, n, g); extra[extras] = &v; ids[extras] = i; gains[extras++] = g;
    }
    if (closing) active = false;
    auto& m = slots[(size_t) M]; const bool ok = ready (M); const auto* mv = ! ok ? nullptr : m.host != nullptr ? &m.host_->tmp : &m.aux->tmp;
    if (mv != nullptr) m.peak = jmax (m.peak.load() * 0.9f, mv->getMagnitude (0, 0, n));
    if (auto* k = takeLink.load()) k->push (mv != nullptr ? *mv : silence, m.aux != nullptr ? m.aux->proc : nullptr, n, extra, gains, ids, extras);
    if (auto* t = tapeLink.load(); t != nullptr && t->pass (mv != nullptr ? *mv : silence, m.aux != nullptr ? m.aux->proc : nullptr, out, n, r, extra, gains, extras)) return true;
    for (int c = 0; c < jmin (2, out.getNumChannels()); ++c) { if (mv != nullptr) out.addFrom (c, 0, *mv, jmin (c, mv->getNumChannels() - 1), 0, n); out.addFrom (c, 0, bus, c, 0, n); }
    return true;
}
// hilo MIDI: lo que se toca en la maquina elegida entra ademas en el secuenciador, por su canal
void MainComponent::Studio::live (const MidiMessage& m)
{
    const int f = visible.load(); if (! active.load() || f < 0 || f == master.load() || armed.load() != f || master.load() == 1) return;
    if (! (m.isNoteOnOrOff() || m.isController() || m.isPitchWheel() || m.isChannelPressure())) return;
    const int ch = slots[(size_t) f].channel.load(); if (trackChannel.load() != ch) return;      // la pista aun no esta lista: sonarian los sonidos de la que manda
    auto x = m; x.setChannel (ch); if (m.isNoteOn()) liveAt[(size_t) m.getNoteNumber()] = jmax (1u, Time::getMillisecondCounter()); keys.addMessageToQueue (x);
}
bool MainComponent::Studio::takeInput (int index, const float* const* in, int channels) { if (! active.load()) return false; if (index == visible.load() || visible.load() < 0) { mic = in; micChannels = in != nullptr ? channels : 0; } return true; }

//============================================================ hilo de mensajes
MainComponent::Studio& MainComponent::studio()
{
    if (studio_ == nullptr)
    {
        studio_ = std::make_unique<Studio>(); auto& s = *studio_; s.slots[1].aux = &xs12Aux; s.slots[2].aux = &mpcAux; s.slots[3].aux = &xs81Aux; s.slots[4].aux = &xs50Aux; s.slots[5].aux = &xs01Aux; s.slots[6].aux = &kingAux; s.slots[0].host_ = &asrAux;
        const auto v = StringArray::fromTokens (props->getUserSettings()->getValue ("estudioMidi"), ";", ""); if (v.size() >= 15) { s.master = jlimit (0, Studio::N - 1, v[0].getIntValue()); for (int i = 0; i < jmin ((int) Studio::N, v.size() - 1); ++i) { const auto p = StringArray::fromTokens (v[i + 1], ",", ""); if (p.size() == 2) { s.slots[(size_t) i].channel = jlimit (1, 16, p[0].getIntValue()); s.slots[(size_t) i].level = jlimit (0.0f, 1.0f, p[1].getFloatValue()); } } }
        studioLink = studio_.get();
        struct Watch : Timer { MainComponent& o; explicit Watch (MainComponent& m) : o (m) { startTimerHz (10); } void timerCallback() override { o.studioTrack(); } }; studioWatch = std::make_unique<Watch> (*this);
    }
    return *studio_;
}
// en que pista esta la que manda: de ahi sale a donde va el teclado
void MainComponent::studioTrack()
{
    auto& s = *studio_; const int M = s.master.load(); if (! studioHas (M)) { s.trackChannel = 0; return; }
    if (M == 10) { if (auto* p = dynamic_cast<Mpc60Processor*> (roms[3]->proc.get())) s.trackChannel = p->trackNow(); } else if (M == 7) { if (auto* p = dynamic_cast<M1Processor*> (roms[0]->proc.get())) s.trackChannel = p->trackChannel.load(); }
    else if (M == 6) { const auto& p = king->proc; const int r = LiveRack::route (p.project().ch[(size_t) p.selected()].source); s.trackChannel = LiveRack::goesOut (r) ? r % 16 + 1 : 0; }
    else if (M == 0) s.trackChannel = asrReady.load() && s.armed.load() >= 0 ? s.slots[(size_t) s.armed.load()].channel.load() : 0; else if (M == 1) s.trackChannel = 0;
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
    studio(); studioConnect(); if (studioHas (i)) { on(); return; } const int was = visibleMachine(); showMachine (i); studioConnect(); if (was >= 0 && was != i) { if (was == kTape || was == kDesk) showTape (was == kDesk, tape->both); else showMachine (was); }
    on();
}
void MainComponent::studioTurn (bool b)
{
    auto& s = studio(); if (b == s.active.load()) return; if (! b) { s.close = true; s.armed = -1; if (visibleMachine() < 0) s.active = false; if (machineTabs != nullptr) machineTabs->studio (false); return; }
    if (const int v = visibleMachine(); v == 0 || v == 1 || v == 2 || v == 6 || v == 7 || v == 10) s.master = v; studioWake (s.master.load()); s.keys.reset (jmax (8000.0, s.rate)); s.visible = visibleMachine(); s.active = true; if (machineTabs != nullptr) machineTabs->studio (true); saveStudio();
}
void MainComponent::studioMachine (int i, bool on)
{
    auto& s = studio(); if (on) { studioTurn (true); studioWake (i); } else { if (s.armed.load() == i) s.armed = -1; s.slots[(size_t) i].release = true; } s.slots[(size_t) i].on = on;
}
// deja el secuenciador listo para grabar esa maquina: su pista, su canal, y el teclado tocandola
String MainComponent::studioRecordOn (int i)
{
    auto& s = studio(); studioTurn (true); const int M = s.master.load(); if (i == M) { s.armed = -1; showMachine (M); if (M == 2) s.ask = -1 + xstudio::TrackSetter::Drums; else if (M == 10) if (auto* p = dynamic_cast<Mpc60Processor*> (roms[3]->proc.get())) p->prepareTrack (xstudio::TrackSetter::Drums); if (M == 7) if (auto* p = dynamic_cast<M1Processor*> (roms[0]->proc.get())) p->sequencer (M1Sequencer::Own); return "Tocas " + String (machineTabs->names[M]) + ": graba sus propios sonidos"; }
    studioMachine (i, true); const int ch = s.slots[(size_t) i].channel.load(); s.armed = i; showMachine (i); const String name (machineTabs->names[i]);
    if (M == 2) s.ask = ch; else if (M == 10) { if (auto* p = dynamic_cast<Mpc60Processor*> (roms[3]->proc.get())) p->prepareTrack (ch); }
    else if (M == 7) { if (auto* p = dynamic_cast<M1Processor*> (roms[0]->proc.get())) p->sequencer (ch); }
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
    machineTransport (studio().master.load(), what);
}
void MainComponent::machineTransport (int M, int what)
{
    auto& s = studio(); if (! studioHas (M)) return; if (M == s.master.load()) s.told = what;
    if (M == 2) { if (s.active.load()) s.ask = -1 - what; else { const uint8 x[6] { 0xf0, 0x7d, 0x58, 2, (uint8) what, 0xf7 }; MidiMessage m (x, 6, Time::getMillisecondCounterHiRes() * 0.001); mpc->midi.addMessageToQueue (m); } }
    else if (M == 10) { if (auto* p = dynamic_cast<Mpc60Processor*> (roms[3]->proc.get())) { if (what < 2 && p->m.text (0).find ("Song Mode") != std::string::npos) { const int k = what == 0 ? 0x76 : 0x78; p->press (k, true); p->press (k, false); } else p->prepareTrack (-what); } }
    else if (M == 7) { if (auto* p = dynamic_cast<M1Processor*> (roms[0]->proc.get())) p->sequencer (-what); }
    else if (M == 6) { auto& k = king->proc; if (what == 0) k.stop(); else if (what >= 2) k.record (what == 2); else { if (k.recording()) k.toggleRecord(); if (! k.playing()) k.play(); } }
    else if (M == 1) xs12->proc.transport (what != 0, what >= 2);
    else if (M == 0) { auto* h = asrHost.get(); const int k = what == 0 ? 0x17 : 0x1d; if (what >= 2) h->button (0x03, true); Timer::callAfterDelay (120, [h, k] { h->button (k, true); }); Timer::callAfterDelay (240, [h, k, what] { h->button (k, false); if (what >= 2) h->button (0x03, false); });
        if (what == 0) for (int ms : { 1100, 1200 }) Timer::callAfterDelay (ms, [h, ms, this] { if (ms == 1200) h->button (0x23, false); else if (studioLink.load() != nullptr && String (h->panel().screenText()).contains ("KEEP")) h->button (0x23, true); }); }      // guarda lo grabado

}

String MainComponent::mpcLine (int l) const { if (studio_ == nullptr || studio_->lcdSerial.load() == 0) return {}; auto& s = *studio_; const SpinLock::ScopedLockType g (s.lcdLock); return String (CharPointer_ASCII ((const char*) s.lcdData.data() + 4 + 2195 + l * 40), 40); }
// por donde va el secuenciador de una maquina, leido de su pantalla (MPC) o de su motor (Kingston). beat: negras desde el principio
bool MainComponent::masterPosition (int M, double& beat, double& bpm, int& beats, String& shown)
{
    if (M == 6 && king != nullptr) { auto& k = king->proc; const double t = jmax (0.0, k.tick()) / kingston::kPpq; beat = t; beats = 4; bpm = k.project().bpm; shown = String ((int) t / 4 + 1).paddedLeft ('0', 3) + "." + String ((int) t % 4 + 1).paddedLeft ('0', 2) + "." + String ((int) (t * 96) % 96).paddedLeft ('0', 2); return true; }
    auto* q = M == 10 && roms[3] != nullptr ? dynamic_cast<Mpc60Processor*> (roms[3]->proc.get()) : nullptr; if (M != 2 && q == nullptr) return false;
    auto after = [] (const String& t, std::initializer_list<const char*> keys, const char* allowed) { for (auto* k : keys) if (t.contains (k)) { const auto v = t.fromFirstOccurrenceOf (k, false, false).trimStart().initialSectionContainingOnly (allowed); if (v.isNotEmpty()) return v; } return String(); };
    String at, tempo; for (int l = 0; l < 8; ++l) { const String x = q != nullptr ? String (q->m.text (l)) : mpcLine (l); if (at.isEmpty()) at = after (x, { "Now:", "Bar:" }, "0123456789."); if (tempo.isEmpty()) tempo = after (x, { "BPM:", "Tempo:", "Tmpo:" }, "0123456789."); if (const int n = after (x, { "Sig:" }, "0123456789").getIntValue(); n > 0 && n < 17) beats = n; }
    const auto p = StringArray::fromTokens (at, ".", {}); if (p.size() < 3) return false; shown = at; bpm = tempo.getDoubleValue(); beat = (p[0].getIntValue() - 1) * beats + p[1].getIntValue() - 1 + p[2].getIntValue() / 96.0; return beat >= 0;
}
//============================================================ la ventana
struct MainComponent::StudioPanel : public Component, private Timer
{
    MainComponent& o; TextButton power, rec { "GRABAR" }, over { "OVERDUB" }, stop { "PARAR" }, play { "TOCAR" }, sample { "SAMPLEAR EN LA XS-12" }; ToggleButton fromMachines { "las otras maquinas" }, fromMic { "microfono / linea" }; ComboBox master; Label info; String text, told;
    static constexpr int kSeq[6] { 2, 10, 0, 1, 7, 6 };
    /** Una maquina: luz (clic = encender), nombre en su color, canal, volumen, medidor, TOCAR Y GRABAR y VER. */
    struct Row : public Component
    {
        struct Name : public ToggleButton
        {
            Colour c; bool boss = false;
            void paintButton (Graphics& g, bool over, bool) override
            {
                const bool on = getToggleState(); auto r = getLocalBounds().toFloat();
                const auto led = r.removeFromLeft (22.0f).withSizeKeepingCentre (9.0f, 9.0f);
                if (on) { g.setColour (theme::green.withAlpha (0.25f)); g.fillEllipse (led.expanded (3.0f)); }
                g.setColour (on ? theme::green : theme::bevelLight); g.fillEllipse (led);
                r = r.reduced (1.0f);
                g.setGradientFill (ColourGradient::vertical (theme::panel.interpolatedWith (c, on ? 0.50f : 0.24f), r.getY(), theme::panel.interpolatedWith (c, on ? 0.24f : 0.10f), r.getBottom())); g.fillRoundedRectangle (r, 5.0f);
                if (on) { g.setColour (c.withAlpha (0.25f)); g.drawRoundedRectangle (r.expanded (0.8f), 6.0f, 2.0f); }
                g.setColour (over && isEnabled() ? c.brighter (0.4f) : c); g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.3f);
                g.setColour (Colours::white.withAlpha (on ? 1.0f : 0.85f)); g.setFont (theme::uiFont (13.0f)); g.drawText (getButtonText(), r, Justification::centred);
            }
        } on;
        ComboBox ch; Slider vol { Slider::LinearHorizontal, Slider::NoTextBox }; TextButton use, see { "VER" }; int i = 0; float peak = 0; bool isMaster = false, armed = false; Colour c;
        Rectangle<int> meterArea() const { return { 460, getHeight() / 2 - 6, getWidth() - 460 - 236, 12 }; }
        void paint (Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat().withTrimmedBottom (3.0f);
            g.setGradientFill (ColourGradient::vertical (theme::panelLight.interpolatedWith (theme::panel, 0.45f), 0.0f, theme::panel, r.getBottom())); g.fillRoundedRectangle (r, 6.0f);
            g.setColour (isMaster ? theme::wave : armed ? theme::red : theme::bevelLight.withAlpha (0.6f)); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, isMaster || armed ? 1.4f : 1.0f);
            if (isMaster)
            {
                const Rectangle<int> tag (210, 5, 104, getHeight() - 13); theme::drawPill (g, tag.toFloat(), theme::amber, false); g.setColour (theme::amber.brighter (0.3f)); g.setFont (theme::uiFont (11.0f, true)); g.drawText ("SECUENCIADOR", tag, Justification::centred);
                g.setColour (theme::textDim); g.setFont (theme::uiFont (12.0f)); g.drawText ("manda a las demas", 322, 0, 134, getHeight() - 3, Justification::centredLeft);
            }
            else { g.setColour (theme::textDim); g.setFont (theme::uiFont (11.5f)); g.drawText ("Vol", 322, 0, 24, getHeight() - 3, Justification::centredLeft); }
            const auto m = meterArea().translated (0, -1); g.setColour (theme::lcdBg); g.fillRoundedRectangle (m.toFloat(), 3.0f);
            const int n = jmax (8, m.getWidth() / 7); const float w = (float) (m.getWidth() - 4) / (float) n, lit = std::sqrt (jlimit (0.0f, 1.0f, peak));
            for (int k = 0; k < n; ++k) { const float at = (float) k / (float) n; g.setColour (at < lit ? (at > 0.88f ? theme::hot : at > 0.7f ? theme::amber : theme::wave) : theme::bevelLight.withAlpha (0.3f)); g.fillRect ((float) m.getX() + 2 + (float) k * w, (float) m.getY() + 2, w - 1.5f, (float) m.getHeight() - 4); }
        }
        void resized() override { const int h = getHeight() - 9; on.setBounds (6, 3, 196, h); ch.setBounds (210, 3, 104, h); vol.setBounds (346, 3, 106, h); use.setBounds (getWidth() - 226, 3, 164, h); see.setBounds (getWidth() - 56, 3, 50, h); }
    };
    static constexpr int rowH = 31; Rectangle<int> gPower, gSeq, gSample, gScreen, lcdArea, infoArea;
    /** La cinta y la mesa: no llevan MIDI, reciben el sonido del estudio. */
    struct Gear : public Component
    {
        Row::Name on; TextButton use, see { "VER" }; String what; Colour c;
        void paint (Graphics& g) override { const auto r = getLocalBounds().toFloat().withTrimmedBottom (3.0f); g.setGradientFill (ColourGradient::vertical (theme::panelLight.interpolatedWith (theme::panel, 0.45f), 0.0f, theme::panel, r.getBottom())); g.fillRoundedRectangle (r, 6.0f); g.setColour (on.getToggleState() ? c : theme::bevelLight.withAlpha (0.6f)); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, on.getToggleState() ? 1.4f : 1.0f); g.setColour (theme::textDim); g.setFont (theme::uiFont (12.0f)); g.drawText (what, 212, 0, getWidth() - 212 - 236, getHeight() - 3, Justification::centredLeft); }
        void resized() override { const int h = getHeight() - 9; on.setBounds (6, 3, 196, h); use.setBounds (getWidth() - 226, 3, 164, h); see.setBounds (getWidth() - 56, 3, 50, h); }
    };
    Gear gear[2]; Component list; Viewport view; ComboBox shown; TextButton prev { "<" }, next { ">" }, open { "ABRIR SU PANEL" }, multi, seeMulti { "EXPORTAR CANCION..." };
    // ---- la pantalla
    uint32_t lcdVersion = 0; int lcdMachine = -1; Image lcdImage; uint32 lcdDrawn = 0; String bar { "-" }, tempo { "-" }, state, recTo, sound; Colour stateColour; uint32 moved = 0;
    int screenOf() const { const int k = shown.getSelectedId(); return k > 1 ? k - 2 : o.studio().master.load(); }
    static xstudio::PhotoPanel* photoIn (Component* c) { if (c == nullptr) return nullptr; if (auto* p = dynamic_cast<xstudio::PhotoPanel*> (c)) return p; for (auto* k : c->getChildren()) if (auto* p = photoIn (k)) return p; return nullptr; }
    void readScreen()
    {
        auto& s = o.studio(); const int i = screenOf(), M = s.master.load(); const bool on = s.active.load(); const auto now = Time::getMillisecondCounter(); String b, t; bool playing = false, recording = false;
        if (on && (i == 2 || M == 2)) s.wantLcd = true;
        // compas y tempo: los de la que manda
        { double beat = 0, bpm = 0; int beats = 4; if (o.masterPosition (M, beat, bpm, beats, b)) { if (bpm > 0) t = String (bpm, 1); if (b != bar) moved = now; } }
        if (M == 6 && o.king != nullptr) { playing = o.king->proc.playing(); recording = o.king->proc.recording(); }
        else if (M == 2 || M == 10) { playing = now - moved < 900 && moved != 0; recording = playing && s.told.load() >= 2; }
        else { playing = s.told.load() > 0; recording = s.told.load() >= 2; }
        if (b.isNotEmpty()) bar = b; else if (M != 2 && M != 10) bar = "-"; if (t.isNotEmpty()) tempo = t; else if (M != 2 && M != 10) tempo = "-";
        if (i == M) { state = ! on ? "ESTUDIO APAGADO" : recording ? "GRABANDO" : playing ? "TOCANDO" : "PARADA"; stateColour = recording && on ? theme::red.brighter (0.2f) : playing && on ? theme::green : theme::textDim; }
        else { const auto& q = s.slots[(size_t) i]; const bool has = o.studioHas (i) && q.on.load(), loud = on && q.peak.load() > 0.004f; state = ! has ? "DESCONECTADA" : loud ? "SONANDO" : "EN ESPERA"; stateColour = loud ? theme::green : theme::textDim; }
        const int a = s.armed.load(); recTo = ! on ? String ("-") : a >= 0 ? String (o.machineTabs->names[a]) + (M == 1 ? String() : " - canal " + String (s.slots[(size_t) a].channel.load())) : "sus propios sonidos";
        const auto names = romwaves::riddimNames(); const int r = i < 3 ? s.riddim[(size_t) i] : i >= 7 && o.roms[(size_t) (i - 7)] != nullptr ? o.roms[(size_t) (i - 7)]->proc->riddimNow : -1;
        sound = i == 6 && o.king != nullptr ? String (CharPointer_UTF8 (o.king->proc.project().name.c_str())) : isPositiveAndBelow (r, names.size()) ? names[r] : i != M ? "canal " + String (s.slots[(size_t) i].channel.load()) : String ("-");
        // la pantalla: solo se repinta si cambia
        uint32_t v = (uint32_t) i * 7919u + (on ? 1u : 0u); if (i == 2) v += s.lcdSerial.load() * 31u; else if (auto* p = photoIn (o.roomOf (i))) { if (auto* w = p->mainScreen()) v += w->version() * 31u; } else v += (uint32_t) (bar + tempo + state + sound).hashCode();
        if (v != lcdVersion) { lcdVersion = v; repaint (lcdArea); } repaint (infoArea);
    }
    void message (Graphics& g, const StringArray& lines) { auto r = lcdArea.reduced (16, 12); g.setColour (Colour (0xffa6f3ff)); g.setFont (theme::monoFont (16.0f, true)); for (auto& l : lines) g.drawText (l, r.removeFromTop (24), Justification::centredLeft, true); }
    void paintScreen (Graphics& g)
    {
        g.setGradientFill (ColourGradient::vertical (Colour (0xff10202b), (float) gScreen.getY(), Colour (0xff0c1620), (float) gScreen.getBottom())); g.fillRoundedRectangle (gScreen.toFloat(), 8.0f); g.setColour (theme::wave.withAlpha (0.55f)); g.drawRoundedRectangle (gScreen.toFloat().reduced (0.5f), 8.0f, 1.0f);
        g.setColour (theme::wave.brighter (0.5f)); g.setFont (theme::uiFont (13.0f, true).withExtraKerningFactor (0.06f)); g.drawText ("PANTALLA", gScreen.getX() + 12, gScreen.getY(), 90, 34, Justification::centredLeft);
        const auto box = lcdArea.toFloat(); g.setGradientFill (ColourGradient::vertical (Colour (0xff0e3a4a), box.getY(), Colour (0xff0a2a38), box.getBottom())); g.fillRoundedRectangle (box, 5.0f);
        const int i = screenOf(); auto& s = o.studio(); const String name (o.machineTabs->names[i]);
        {
            Graphics::ScopedSaveState keep (g); g.reduceClipRegion (lcdArea.reduced (2));
            if (i == 2)
            {
                if (! s.active.load()) message (g, { name, "Enciende el estudio para ver su pantalla" }); else if (s.lcdSerial.load() == 0) message (g, { name, "Esperando su pantalla..." });
                else
                {
                    if (lcdImage.isNull()) lcdImage = Image (Image::ARGB, 240, 64, true);
                    if (lcdDrawn != s.lcdSerial.load()) { const SpinLock::ScopedLockType l (s.lcdLock); lcdDrawn = s.lcdSerial.load(); Image::BitmapData d (lcdImage, Image::BitmapData::writeOnly); for (int k = 0; k < 240 * 64; ++k) d.setPixelColour (k % 240, k / 240, (s.lcdData[(size_t) (4 + k / 7)] >> (k % 7) & 1) != 0 ? Colour (0xffa6f3ff) : Colours::transparentBlack); }
                    g.setImageResamplingQuality (Graphics::mediumResamplingQuality); g.drawImage (lcdImage, box.reduced (10, 6), RectanglePlacement::centred);
                }
            }
            else if (auto* p = photoIn (o.roomOf (i)); p != nullptr && p->mainScreen() != nullptr) { const auto* w = p->mainScreen(); const auto in = box.reduced (8, 6); const float k = jmin (in.getWidth() / w->r.getWidth(), in.getHeight() / w->r.getHeight()); w->draw (g, Rectangle<float> (w->r.getWidth() * k, w->r.getHeight() * k).withCentre (in.getCentre())); }
            else if (! o.studioHas (i)) message (g, { name, "Apagada: pulsa su nombre para encenderla" });
            else if (i == 6 && o.king != nullptr) { auto& k = o.king->proc; message (g, { sound, "Seccion " + String (k.editPattern() + 1) + " de " + String ((int) k.project().pats.size()), "Tempo " + String (k.project().bpm, 1) + " BPM", k.playing() ? "Compas " + bar : String ("Parada"), k.recording() ? "GRABANDO en el canal " + String (k.selected() + 1) : "Canal elegido: " + String (k.selected() + 1) }); }
            else message (g, { name, "Esta maquina no tiene pantalla", state });
        }
        g.setColour (Colour (0xff05090d)); g.drawRoundedRectangle (box, 5.0f, 2.0f);
        auto a = infoArea; const int h = a.getHeight() / 6; const Colour own (o.machineTabs->cols[i]);
        auto row = [&] (const char* k, const String& v, Colour c, bool big) { auto r = a.removeFromTop (h); g.setColour (theme::bevelLight.withAlpha (0.5f)); g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1); g.setColour (theme::textDim); g.setFont (theme::uiFont (12.0f)); g.drawText (k, r, Justification::centredLeft); g.setColour (c); g.setFont (big ? theme::monoFont (18.0f, true) : theme::uiFont (12.5f, true)); g.drawText (v, r.withTrimmedLeft (64), Justification::centredRight, true); };
        row ("Maquina", name, own.brighter (0.5f), false); row ("Estado", state, stateColour, false); row ("Compas", bar, theme::wave.brighter (0.2f), true); row ("Tempo", tempo, theme::wave.brighter (0.2f), true); row ("Graba", recTo, o.studio().armed.load() >= 0 ? theme::red.brighter (0.3f) : theme::text, false); row ("Sonido", sound, theme::text, false);
    }
    std::array<Row, Studio::N> rows;
    explicit StudioPanel (MainComponent& m) : o (m)
    {
        auto& s = o.studio(); for (auto* c : std::initializer_list<Component*> { &power, &rec, &over, &stop, &play, &sample, &fromMachines, &fromMic, &master, &info }) { addAndMakeVisible (c); c->setWantsKeyboardFocus (false); }
        for (int k = 0; k < 6; ++k) master.addItem (o.machineTabs->names[kSeq[k]], kSeq[k] + 1); master.setSelectedId (s.master.load() + 1, dontSendNotification); master.setTooltip ("La maquina cuyo secuenciador graba y toca a todas las demas");
        master.onChange = [this] { auto& t = o.studio(); const int m2 = master.getSelectedId() - 1; if (m2 < 0 || m2 == t.master.load()) return; t.armed = -1; for (auto& q : t.slots) q.release = true; const bool on = t.active.load(); if (on) o.studioWake (m2); t.slots[(size_t) m2].on = false; t.master = m2; o.saveStudio(); text = String (o.machineTabs->names[m2]) + " lleva el secuenciador"; };
        power.onClick = [this] { o.studioTurn (! o.studio().active.load()); master.setSelectedId (o.studio().master.load() + 1, dontSendNotification); text = o.studio().active.load() ? "Enciende las maquinas que quieras: suenan todas a la vez" : "Estudio apagado: cada maquina va por su cuenta"; };
        rec.onClick = [this] { o.studioTurn (true); o.studioTransport (2); }; over.onClick = [this] { o.studioTurn (true); o.studioTransport (3); }; stop.onClick = [this] { o.studioTransport (0); }; play.onClick = [this] { o.studioTransport (1); };
        rec.setTooltip ("Graba la pista elegida desde el principio (borra lo que tenia)"); over.setTooltip ("Graba encima, sin borrar lo que ya esta"); rec.setColour (TextButton::buttonColourId, Colour (0xffc02a36)); over.setColour (TextButton::buttonColourId, Colour (0xff9a6a14)); play.setColour (TextButton::buttonColourId, Colour (0xff1f9a52));
        fromMachines.setToggleState (s.machinesIn, dontSendNotification); fromMachines.onClick = [this] { o.studio().machinesIn = fromMachines.getToggleState(); }; fromMic.setToggleState (s.micIn, dontSendNotification); fromMic.onClick = [this] { o.studio().micIn = fromMic.getToggleState(); };
        sample.onClick = [this] { auto& p = o.xs12->proc; if (p.sampling()) { p.sampleToPad (0); return; } PopupMenu m2; m2.addSectionHeader ("Al pad del banco " + String::charToString (juce_wchar ('A' + p.currentBank()))); for (int i = 0; i < 8; ++i) m2.addItem ("Pad " + String (i + 1), [this, i] { o.xs12->proc.sampleToPad (i); }); m2.showMenuAsync (PopupMenu::Options().withTargetComponent (sample)); };
        info.setFont (FontOptions (13.0f)); info.setColour (Label::textColourId, theme::amber.brighter (0.3f)); info.setMinimumHorizontalScale (0.7f);
        for (int i = 0; i < Studio::N; ++i)
        {
            auto& r = rows[(size_t) i]; r.i = i; r.c = Colour (o.machineTabs->cols[i]); r.on.c = r.c; list.addAndMakeVisible (r); for (auto* c : std::initializer_list<Component*> { &r.on, &r.ch, &r.vol, &r.use, &r.see }) { r.addAndMakeVisible (c); c->setWantsKeyboardFocus (false); }
            r.on.setButtonText (o.machineTabs->names[i]); r.on.onClick = [this, i] { o.studioMachine (i, rows[(size_t) i].on.getToggleState()); text = rows[(size_t) i].on.getToggleState() ? String (o.machineTabs->names[i]) + " encendida y conectada" : String (o.machineTabs->names[i]) + " desconectada"; };
            for (int c = 1; c <= 16; ++c) r.ch.addItem ("Canal " + String (c), c); r.ch.setSelectedId (s.slots[(size_t) i].channel, dontSendNotification); r.ch.onChange = [this, i] { auto& q = o.studio().slots[(size_t) i]; q.release = true; q.channel = rows[(size_t) i].ch.getSelectedId(); o.saveStudio(); };
            r.vol.setRange (0, 1); r.vol.setValue (s.slots[(size_t) i].level, dontSendNotification); r.vol.setDoubleClickReturnValue (true, 0.8); r.vol.onValueChange = [this, i] { o.studio().slots[(size_t) i].level = (float) rows[(size_t) i].vol.getValue(); }; r.vol.onDragEnd = [this] { o.saveStudio(); };
            r.use.onClick = [this, i] { text = o.studioRecordOn (i); }; r.use.setTooltip ("Abre la maquina, prepara su pista en el secuenciador y el teclado pasa a tocarla"); r.see.onClick = [this, i] { o.showMachine (i); };
        }
        text = o.studio().active.load() ? "Estudio encendido" : "1. Enciende el estudio.  2. Pulsa TOCAR Y GRABAR en una maquina.  3. GRABAR y toca"; for (int k = 0; k < 2; ++k)
        {
            auto& r = gear[k]; const int id = k == 0 ? kTape : kDesk; r.c = r.on.c = Colour (o.machineTabs->cols[id]); r.on.setButtonText (o.machineTabs->names[id]); r.what = k == 0 ? "la cinta: 16 pistas para grabar todo el estudio" : "la mesa: cada maquina por su canal"; list.addAndMakeVisible (r); for (auto* c : std::initializer_list<Component*> { &r.on, &r.use, &r.see }) { r.addAndMakeVisible (c); c->setWantsKeyboardFocus (false); }
            r.see.onClick = [this, k] { o.showTape (k == 1, false); }; r.use.setColour (TextButton::buttonColourId, Colour (0xff9a6a14)); r.use.onClick = [this, k] { if (k == 0) o.studioRecord (1); else o.studioDesk(); }; r.on.onClick = r.use.onClick;
        }
        view.setViewedComponent (&list, false); view.setScrollBarsShown (true, false); addAndMakeVisible (view); shown.addItem ("Sigue al secuenciador", 1); for (int i = 0; i < Studio::N; ++i) shown.addItem (o.machineTabs->names[i], i + 2); shown.setSelectedId (1, dontSendNotification);
        for (auto* c : std::initializer_list<Component*> { &shown, &prev, &next, &open, &multi, &seeMulti }) { addAndMakeVisible (c); c->setWantsKeyboardFocus (false); } shown.setTooltip ("La pantalla de la que manda, o la de la maquina que elijas"); shown.onChange = [this] { o.studio().freshLcd = true; timerCallback(); };
        prev.onClick = [this] { shown.setSelectedId ((screenOf() + Studio::N - 1) % Studio::N + 2); }; next.onClick = [this] { shown.setSelectedId ((screenOf() + 1) % Studio::N + 2); }; open.onClick = [this] { o.showMachine (screenOf()); };
        multi.setTooltip ("Graba en tiempo real lo que suena, para llevarlo despues al multipista (elige estereo, mono o por canales en la barra GRABAR de la maquina)"); multi.setColour (TextButton::buttonColourId, Colour (0xffc02a36)); multi.onClick = [this] { o.studioRecord (2); }; seeMulti.setTooltip ("Toca entera la cancion o secuencia de la que manda y la lleva al Multipista (en un track o por pistas) o a la Playlist de Crear"); seeMulti.setColour (TextButton::buttonColourId, Colour (0xff1f9a52)); seeMulti.onClick = [this] { if (o.exporting()) o.exportCut(); else o.exportMenu (seeMulti); };
        o.studio().freshLcd = true; setSize (900, 340 + 21 * rowH); startTimerHz (12); timerCallback();
    }
    void timerCallback() override
    {
        auto& s = o.studio(); const bool on = s.active.load(); const int M = s.master.load(); power.setButtonText (on ? "ENCENDIDO" : "ENCENDER"); power.setColour (TextButton::buttonColourId, Colour (0xff1f9a52)); power.setToggleState (on, dontSendNotification);
        for (int i = 0; i < Studio::N; ++i)
        {
            auto& r = rows[(size_t) i]; auto& q = s.slots[(size_t) i]; const bool m = i == M; r.isMaster = m; r.on.setToggleState (m ? on : q.on.load(), dontSendNotification); r.on.setEnabled (! m); r.ch.setVisible (! m); r.vol.setVisible (! m); const bool arm = m ? on && s.armed.load() < 0 : s.armed.load() == i; r.use.setButtonText (m ? "TOCAR SUS SONIDOS" : arm ? "LISTA PARA GRABAR" : "TOCAR Y GRABAR"); r.armed = arm && ! m; if (arm) r.use.setColour (TextButton::buttonColourId, Colour (m ? 0xff0e7a9a : 0xffc02a36)); else r.use.removeColour (TextButton::buttonColourId); r.peak = on ? q.peak.load() : 0; r.repaint();
        }
        { const bool sv = M == 1 && o.studioHas (1); if (sv != sample.isVisible()) { sample.setVisible (sv); resized(); } } if (sample.isVisible()) { o.xs12->proc.pollCapture(); sample.setButtonText (o.xs12->proc.sampling() ? "PARAR" : "A UN PAD..."); }
        if (o.studioHas (M) && (M == 10 || M == 7)) if (const auto t = o.roms[M == 10 ? 3 : 0]->proc->status(); t != told) { if (told.isNotEmpty() && (t.contains ("ista") || t.contains ("para la") || t.startsWith ("M1:"))) text = t; told = t; }
        { const ScopedLock l (o.studioTextLock); if (o.studioText.isNotEmpty()) { text = o.studioText; o.studioText.clear(); } } { const bool t = o.studioRecording (1), m = o.studioRecording (2); gear[0].on.setToggleState (t, dontSendNotification); gear[0].use.setButtonText (t ? "PARAR LA CINTA" : "GRABAR EN CINTA"); const bool d = o.studioDeskOn(); gear[1].on.setToggleState (d, dontSendNotification); gear[1].use.setButtonText (d ? "SACAR DE LA MESA" : "PASAR POR LA MESA"); multi.setButtonText (m ? "PARAR" : "GRABAR AUDIO"); multi.setToggleState (m, dontSendNotification); const bool kept = o.studioTakes() > 0, ex = o.exporting(); seeMulti.setButtonText (ex ? "CORTAR AQUI" : "EXPORTAR CANCION..."); seeMulti.setEnabled (ex || (! m && o.takesSaving == 0)); multi.setEnabled (! ex); if (const String f = "Sigue al secuenciador: " + String (o.machineTabs->names[M]); shown.getItemText (0) != f) { shown.changeItemText (1, f); if (shown.getSelectedId() == 1) { shown.setSelectedId (0, dontSendNotification); shown.setSelectedId (1, dontSendNotification); } } info.setText (t || m || o.takesSaving > 0 || ex || Time::getMillisecondCounter() < o.exportTextUntil || (kept && ! on) || (kept && Time::getMillisecondCounter() / 4000 % 2 == 0) ? o.studioTakeText() : text, dontSendNotification); } readScreen(); repaint (0, 0, getWidth(), 32);
    }
    void paint (Graphics& g) override
    {
        g.fillAll (theme::background); theme::drawPanelTop (g, getLocalBounds().withHeight (32));
        g.setColour (theme::text); g.setFont (theme::uiFont (14.0f, true).withExtraKerningFactor (0.06f)); g.drawText ("ESTUDIO MIDI", 12, 0, 140, 32, Justification::centredLeft);
        int n = 0; for (auto& r : rows) n += r.on.getToggleState() ? 1 : 0; for (auto& r : gear) n += r.on.getToggleState() ? 1 : 0; g.setColour (theme::textDim); g.setFont (theme::uiFont (12.0f)); g.drawText (String (Studio::N + 2) + " maquinas  -  " + String (n) + " encendidas", 150, 0, 300, 32, Justification::centredLeft);
        theme::drawGroup (g, gPower, "ESTUDIO"); theme::drawGroup (g, gSeq, "SECUENCIADOR"); theme::drawGroup (g, gSample, "SAMPLEA"); paintScreen (g);
    }
    void resized() override
    {
        auto top = getLocalBounds().withTrimmedTop (38).withHeight (56).reduced (8, 0); gPower = top.removeFromLeft (134); top.removeFromLeft (6); gSample = top.removeFromRight (300); top.removeFromRight (6); gSeq = top;
        auto in = [] (Rectangle<int> a) { return a.withTrimmedTop (18).reduced (8, 0).withTrimmedBottom (8); }; power.setBounds (in (gPower));
        { auto a = in (gSeq); master.setBounds (a.removeFromLeft (110)); a.removeFromLeft (8); const int w = a.getWidth() / 4; for (auto* b : { &play, &stop, &rec, &over }) b->setBounds (a.removeFromLeft (w).reduced (2, 0)); }
        { auto a = in (gSample); if (sample.isVisible()) { sample.setBounds (a.removeFromRight (96)); a.removeFromRight (4); } fromMachines.setBounds (a.removeFromLeft (a.getWidth() * 53 / 100)); fromMic.setBounds (a); }
        gScreen = getLocalBounds().withTrimmedTop (100).withHeight (196).reduced (8, 0); { auto a = gScreen.reduced (10, 5).withHeight (25).withTrimmedLeft (94); shown.setBounds (a.removeFromLeft (250)); open.setBounds (a.removeFromRight (130)); a.removeFromRight (6); next.setBounds (a.removeFromRight (30)); a.removeFromRight (4); prev.setBounds (a.removeFromRight (30)); }
        { auto a = gScreen.withTrimmedTop (36).reduced (12, 0).withTrimmedBottom (10); infoArea = a.removeFromRight (270); a.removeFromRight (14); lcdArea = a; }
        auto foot = getLocalBounds().removeFromBottom (36).reduced (8, 4); seeMulti.setBounds (foot.removeFromRight (190)); foot.removeFromRight (6); multi.setBounds (foot.removeFromRight (130)); foot.removeFromRight (6); info.setBounds (foot);
        view.setBounds (8, 302, getWidth() - 16, getHeight() - 302 - 38); const int w = view.getWidth() - (view.getHeight() < 21 * rowH ? view.getScrollBarThickness() : 0); list.setSize (w, 21 * rowH); for (int i = 0; i < Studio::N; ++i) rows[(size_t) i].setBounds (0, i * rowH, w, rowH); for (int k = 0; k < 2; ++k) gear[k].setBounds (0, (Studio::N + k) * rowH, w, rowH);
    }
};
void MainComponent::showStudio()
{
    ensureMachineTabs(); studio(); if (studioWindow != nullptr) { studioWindow->setVisible (! studioWindow->isVisible()); if (studioWindow->isVisible()) studioWindow->toFront (false); return; }
    struct Window : DocumentWindow { Window() : DocumentWindow ("ESTUDIO MIDI", theme::panel, DocumentWindow::closeButton) { setUsingNativeTitleBar (false); setTitleBarHeight (24); setAlwaysOnTop (true); setWantsKeyboardFocus (false); } void closeButtonPressed() override { setVisible (false); } };
    auto w = std::make_unique<Window>(); w->setContentOwned (new StudioPanel (*this), true); w->setResizable (true, false); w->setResizeLimits (820, 480, 1200, 1200); const auto b = getScreenBounds(); const auto* d = Desktop::getInstance().getDisplays().getDisplayForRect (b); const auto a = d != nullptr ? d->userArea : b;
    w->setSize (w->getWidth(), jmin (w->getHeight(), a.getHeight() - 20)); w->setTopLeftPosition (jlimit (a.getX(), jmax (a.getX(), a.getRight() - w->getWidth()), b.getRight() - w->getWidth() - 24), jlimit (a.getY(), jmax (a.getY(), a.getBottom() - w->getHeight()), b.getY() + 130)); w->setVisible (true); studioWindow = std::move (w);
}
void MainComponent::closeStudio() { asrMidi.mpkOwner = nullptr; mpkWatch.reset(); mpk.reset(); studioWatch.reset(); asrSetter.reset(); studioWindow.reset(); saveStudio(); studioLink = nullptr; if (studio_ != nullptr) { const SpinLock::ScopedLockType l (studio_->lock); studio_->active = false; } }

//============================================================ prueba sin tarjeta de sonido (XSTUDIO_STUDIO_TEST = pestana de la que manda): graba una frase de otra maquina en su secuenciador y la vuelve a tocar
void MainComponent::studioSelfTest()
{
    struct Pump : Thread { MainComponent& o; std::atomic<double> used { 0 }; std::atomic<int> blocks { 0 }; std::atomic<float> top { 0 }, rec { 0 }, boss { 0 }, guest { 0 }; int G = 7; std::vector<float> cap; std::atomic<bool> capture { false }; explicit Pump (MainComponent& m) : Thread ("audio"), o (m) {} ~Pump() override { stopThread (3000); }
        void run() override { AudioBuffer<float> b (2, 480); double next = Time::getMillisecondCounterHiRes(); while (! threadShouldExit()) { b.clear(); const double t = Time::getMillisecondCounterHiRes(); if (auto* a = o.engine.getAuxSource()) { a->takeInput (nullptr, 0, 480, 48000); a->addTo (b, 480, 48000); } used = used.load() + Time::getMillisecondCounterHiRes() - t; ++blocks; if (auto* s = o.studio_.get()) { boss = jmax (boss.load(), s->slots[(size_t) s->master.load()].peak.load()); guest = jmax (guest.load(), s->slots[(size_t) G].peak.load()); } if (const auto* q = o.roms[3] != nullptr ? dynamic_cast<Mpc60Processor*> (o.roms[3]->proc.get()) : nullptr) rec = jmax (rec.load(), std::abs (q->m.input)); top = jmax (top.load(), b.getMagnitude (0, 480)); if (capture.load() && cap.size() < 96000) cap.insert (cap.end(), b.getReadPointer (0), b.getReadPointer (0) + 480); next += 10; const double w = next - Time::getMillisecondCounterHiRes(); if (w > 0) wait ((int) w); else if (w < -200) next = Time::getMillisecondCounterHiRes(); } } };
    struct Test : Timer
    {
        MainComponent& o; Pump pump; Component::SafePointer<xstudio::PhotoPanel> photo; int M, G, step = 0, wait = 0; double at = 0;
        Test (MainComponent& m, int master, int guest) : o (m), pump (m), M (master), G (guest) { pump.G = jmin (15, G); if (M == 0) o.studioWake (0); o.showMachine (M); o.asrAux.tmp.setSize (2, 4096); pump.startThread (Thread::Priority::highest); startTimer (100); }
        String line (int l) { if (M == 10) return dynamic_cast<Mpc60Processor*> (o.roms[3]->proc.get())->m.text (l); return {}; }
        void note (int n, bool on) { o.injectMidiForTests (on ? MidiMessage::noteOn (1, n, (uint8) 100) : MidiMessage::noteOff (1, n)); }
        void say (const char* s) { std::printf ("[%6.1f] %s\n", at, s); std::fflush (stdout); }
        void state (const char* s) { auto& q = o.studio().slots[(size_t) jmin (15, G)]; std::printf ("[%6.1f] %s: notas que le llegan %d, nivel %.3f, salida %.3f, la que manda %.3f, audio %.0f%%\n", at, s, q.hits.exchange (0), pump.guest.exchange (0), pump.top.exchange (0), pump.boss.exchange (0), 100 * pump.used.exchange (0) / jmax (1, pump.blocks.exchange (0)) / 10); if (M == 10) std::printf ("     entrada REC IN %.3f\n", pump.rec.exchange (0)); { const ScopedLock sl (o.studioTextLock); if (o.studioText.isNotEmpty()) std::printf ("     %s\n", o.studioText.toRawUTF8()); } std::printf ("     pista %d\n", o.studio().trackChannel.load()); if (M == 7) { auto* q = dynamic_cast<M1Processor*> (o.roms[0]->proc.get()); std::printf ("     [%s][%s] %s\n", q->m.text (0).c_str(), q->m.text (1).c_str(), q->status().toRawUTF8()); } if (M == 0) std::printf ("     [%s]\n", o.asrHost->panel().screenText().c_str()); if (M == 10) for (int l = 0; l < 6; ++l) std::printf ("     |%s|\n", line (l).toRawUTF8()); std::fflush (stdout); }
        void timerCallback() override
        {
            at += 0.1; if (--wait > 0) return;
            switch (step++)
            {
                case 0: { const bool ok = M == 10 ? line (0).contains ("Play/Record") : at > (M == 0 ? 100 : 45); if (! ok && at < 120) { --step; return; } state ("arrancada"); if (G < 16) std::printf ("%s\n", o.studioRecordOn (G).toRawUTF8()); wait = M == 0 ? 350 : 150; break; }
                case 1: state ("pista preparada"); if (M == 10 && G == 10) { step = 30; wait = 1; break; } if (M == 2 && G == 2) { step = 40; wait = 1; break; } if (G == 99) { step = 70; wait = 1; break; } note (60, true); wait = 5; break; case 2: note (60, false); wait = 10; if (M == 2 || M == 10) { o.injectMidiForTests (MidiMessage::noteOn (10, 40, (uint8) 100)); Timer::callAfterDelay (300, [this] { o.injectMidiForTests (MidiMessage::noteOff (10, 40)); }); } break; case 3: state ("tocando sin grabar"); if (M == 1) { auto& p = o.xs12->proc; o.showMachine (G); p.sampleToPad (0); note (60, true); step = 20; wait = 12; break; } o.studioTransport (2); wait = M == 7 ? 62 : 28; break;
                case 30: case 33: { auto* q = dynamic_cast<Mpc60Processor*> (o.roms[3]->proc.get()); if (step == 34) for (int k = 84; k < 100; ++k) q->m.dram[(size_t) (0xb5b2 + k)] = 0; pump.top = 0; } o.injectMidiForTests (MidiMessage::noteOn (10, 36, (uint8) 100)); wait = 4; break; case 31: case 34: { auto* q = dynamic_cast<Mpc60Processor*> (o.roms[3]->proc.get()); std::printf ("BANK 2 %d: la nota 36 del controlador pulsa el pad %d, salida %.3f\n", (int) q->m.led (10), q->played (36), pump.top.exchange (0)); o.injectMidiForTests (MidiMessage::noteOff (10, 36)); q->press (0x5c, true); wait = 3; break; }
                case 32: case 35: dynamic_cast<Mpc60Processor*> (o.roms[3]->proc.get())->press (0x5c, false); wait = 6; if (step == 36) { o.injectMidiForTests (MidiMessage::noteOff (10, 36)); dynamic_cast<Mpc60Processor*> (o.roms[3]->proc.get())->press (0x5c, true); Timer::callAfterDelay (100, [this] { dynamic_cast<Mpc60Processor*> (o.roms[3]->proc.get())->press (0x5c, false); }); step = 60; wait = 10; } break;
                case 60: case 61: case 62: case 63: case 64: case 65: case 66: case 67: { static const int k[8][2] { { 1, 36 }, { 1, 44 }, { 1, 51 }, { 1, 60 }, { 10, 82 }, { 10, 48 }, { 9, 40 }, { 10, 99 } }; const int i = step - 61; pump.top = 0; o.injectMidiForTests (MidiMessage::noteOn (k[i][0], k[i][1], (uint8) 100)); wait = 9; Timer::callAfterDelay (450, [this, i] { auto* q = dynamic_cast<Mpc60Processor*> (o.roms[3]->proc.get()); std::printf ("banco %d, canal %d nota %d: pad %d, salida %.3f\n", (int) q->m.led (10) + 1, k[i][0], k[i][1], q->played (k[i][1]), pump.top.load()); o.injectMidiForTests (MidiMessage::noteOff (k[i][0], k[i][1])); }); if (step == 68) step = 17; break; }
                case 40: case 41: case 42: case 43: case 44: case 45: pump.top = 0; o.injectMidiForTests (MidiMessage::noteOn (10, step - 5, (uint8) 110)); wait = 4; { const int n = step - 5; Timer::callAfterDelay (350, [this, n] { std::printf ("pad %d de la MPC3000: %.3f\n", n - 35, pump.top.load()); o.injectMidiForTests (MidiMessage::noteOff (10, n)); }); } if (step == 46) { step = 50; wait = 10; } break;
                case 50: { static MemoryBlock mb; o.mpc->plugin->getStateInformation (mb); std::printf ("proyecto MPC3000: %d bytes\n", (int) mb.getSize()); o.mpc->plugin->setStateInformation (mb.getData(), (int) mb.getSize()); wait = 40; break; } case 51: pump.top = 0; o.injectMidiForTests (MidiMessage::noteOn (10, 37, (uint8) 110)); wait = 4; break; case 52: std::printf ("abierto y suena: %.3f\n", pump.top.load()); step = 17; break;
                // libreria: clic de raton en un pad (abre la ventana), dos sonidos distintos a dos pads, y se comprueba que cada pad suena distinto y como su original
                case 70: { auto* room = o.machineRoom(); std::function<xstudio::PhotoPanel* (Component&)> find = [&] (Component& c) -> xstudio::PhotoPanel* { if (auto* p = dynamic_cast<xstudio::PhotoPanel*> (&c)) return p; for (auto* k : c.getChildren()) if (auto* p = find (*k)) return p; return nullptr; };
                    photo = room != nullptr ? find (*room) : nullptr; std::printf ("panel %d, grupos %d:", photo != nullptr, (int) xstudio::SoundLibrary::get().groups.size()); for (auto& g : xstudio::SoundLibrary::get().groups) if (! g.name.startsWith ("Akai")) std::printf (" %s(%d)", g.name.toRawUTF8(), (int) g.items.size()); std::printf ("\n"); wait = 5; break; }
                case 71: case 73: { const int k = step == 72 ? 0 : 1; const bool ok = photo != nullptr ? photo->clickPad (k * 3) : false; auto* w = xstudio::PadLibraryWindow::current(); if (M == 6 && w == nullptr) if (auto* e = o.king->editor.get()) { std::function<Component* (Component&)> pads = [&] (Component& c) -> Component* { if (String (typeid (c).name()).contains ("4Pads")) return &c; for (auto* q : c.getChildren()) if (auto* p = pads (*q)) return p; return nullptr; }; if (auto* p = pads (*e)) { const Point<float> at (18, (float) p->getHeight() - 18); const auto now = Time::getCurrentTime(); const MouseEvent me (Desktop::getInstance().getMainMouseSource(), at, ModifierKeys::leftButtonModifier, 1, 0, 0, 0, 0, p, p, now, at, now, 1, false); p->mouseDown (me); p->mouseUp (me); } w = xstudio::PadLibraryWindow::current(); }
                    std::printf ("clic en el pad %d: %d, ventana %d\n", k * 3 + 1, ok, w != nullptr && w->isVisible()); if (w != nullptr) { const bool put = w->choose (k == 0 ? "TR707" : "Grabaciones reales", k == 0 ? "Cowbell" : "Metales Cortos", true); std::printf ("puesto %d\n", put); } wait = M == 0 ? 160 : 140; break; }
                case 72: case 74: if (auto* w = xstudio::PadLibraryWindow::current()) { const auto f = SystemStats::getEnvironmentVariable ("XSTUDIO_SNAPSHOTS", {}); File p (File (f).getChildFile ("libreria.png")); p.deleteFile(); FileOutputStream os (p); PNGImageFormat().writeImageToStream (w->createComponentSnapshot (w->getLocalBounds()), os); } if (M == 1) o.xs12->proc.pollCapture(); if (M == 10) { o.roms[3]->proc->missed = 0; } std::printf ("dice: %s\n", M == 10 ? o.roms[3]->proc->status().toRawUTF8() : M == 0 ? o.asrHost->news().toRawUTF8() : M == 1 ? (o.xs12->proc.importedName (0) + " / " + o.xs12->proc.importedName (3)).toRawUTF8() : ""); wait = 5; break;
                case 75: case 76: { pump.cap.clear(); pump.capture = true; const int k = step == 76 ? 0 : 1; if (M == 0) { if (k == 0) { photo->clickPad (0); } else photo->clickPad (3); } const int late = M == 0 ? 1500 : 0; wait = 5; Timer::callAfterDelay (150 + late, [this, k] { pump.cap.clear(); if (M == 0) { std::printf ("[%s]\n", o.asrHost->panel().screenText().c_str()); if (k == 0) o.asrHost->key (60, 100); else o.injectMidiForTests (MidiMessage::noteOn (1, 60, (uint8) 100)); } else if (M == 10 && k == 1) o.injectMidiForTests (MidiMessage::noteOn (10, 39, (uint8) 100)); else if (photo != nullptr) photo->clickPad (k * 3); else o.king->proc.padDown (0, 0.9f); }); Timer::callAfterDelay (900 + late, [this, k] { pump.capture = false; if (M == 0) { o.asrHost->key (60, 0); o.injectMidiForTests (MidiMessage::noteOff (1, 60)); } if (M == 6) o.king->proc.padUp (0);
                    File d (File (SystemStats::getEnvironmentVariable ("XSTUDIO_SNAPSHOTS", {})).getChildFile ("pad" + String (M) + "_" + String (k) + ".f32")); d.replaceWithData (pump.cap.data(), pump.cap.size() * 4); if (M == 10) std::printf ("bloques perdidos %d\n", o.roms[3]->proc->missed.exchange (0)); float t = 0; for (float x : pump.cap) t = jmax (t, std::abs (x)); std::printf ("pad %d grabado: %d muestras, pico %.3f\n", k * 3 + 1, (int) pump.cap.size(), t); }); wait = 14 + late / 100; break; }
                case 77: step = 17; if (auto* w = xstudio::PadLibraryWindow::current()) w->setVisible (false); break;
                case 20: note (60, false); wait = 40; break; case 21: o.xs12->proc.pollCapture(); std::printf ("estado %s\n", o.xs12->proc.status().toRawUTF8()); wait = 30; break; case 22: o.xs12->proc.pollCapture(); o.showMachine (1); o.studio().armed = 7; state ("muestra"); std::printf ("pad 1: %s\n", o.xs12->proc.importedName (0).toRawUTF8()); wait = 5; break;
                case 23: note (36, true); wait = 5; break; case 24: note (36, false); wait = 5; break; case 25: std::printf ("XS-12 al tocar su pad: %.3f\n", o.studio().slots[1].peak.load()); state ("su pad"); { MemoryBlock mb; o.xs12->proc.getStateInformation (mb); std::printf ("proyecto XS-12: %d bytes\n", (int) mb.getSize()); o.xs12->proc.restorePad (0); std::printf ("quitada: '%s'\n", o.xs12->proc.importedName (0).toRawUTF8()); o.xs12->proc.setStateInformation (mb.getData(), (int) mb.getSize()); std::printf ("abierto: '%s'\n", o.xs12->proc.importedName (0).toRawUTF8()); } step = 17; break;
                case 4: case 6: case 8: case 10: note (56 + step, true); wait = 3; break; case 5: case 7: case 9: case 11: note (55 + step, false); wait = 3; break;
                case 12: state ("grabando"); wait = 5; break; case 13: o.studioTransport (0); wait = 25; break; case 14: state ("parada"); wait = 5; break; case 15: o.studioTransport (1); wait = M == 7 ? 70 : 60; break; case 16: state ("tocando lo grabado"); o.studioTransport (0); wait = 20; break;
                case 17: o.studioTurn (false); wait = 10; break; case 18: state ("estudio apagado"); if (const auto f = SystemStats::getEnvironmentVariable ("XSTUDIO_SNAPSHOTS", {}); f.isNotEmpty()) { o.showStudio(); o.studioWindow->setVisible (true); FileOutputStream os (File (f).getChildFile ("estudio.png")); os.setPosition (0); os.truncate(); PNGImageFormat().writeImageToStream (o.studioWindow->createComponentSnapshot (o.studioWindow->getLocalBounds()), os); FileOutputStream o2 (File (f).getChildFile ("sala.png")); o2.setPosition (0); o2.truncate(); PNGImageFormat().writeImageToStream (o.createComponentSnapshot (o.getLocalBounds()), o2); } break;
                default: stopTimer(); pump.stopThread (3000); JUCEApplicationBase::quit(); break;
            }
        }
    };
    const auto v = StringArray::fromTokens (SystemStats::getEnvironmentVariable ("XSTUDIO_STUDIO_TEST", {}), ",", ""); static std::unique_ptr<Test> t; t = std::make_unique<Test> (*this, v[0].getIntValue(), v.size() > 1 ? v[1].getIntValue() : 7); struct Drop : DeletedAtShutdown { std::unique_ptr<Test>& p; explicit Drop (std::unique_ptr<Test>& q) : p (q) {} ~Drop() override { p.reset(); } }; ignoreUnused (new Drop (t));
}
}
