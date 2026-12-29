// El MPK mini (y controladores parecidos) en todas las maquinas de estudio. Las pestanas de RomStudio (7 en adelante) y la MPC3000 atienden ellas mismas sus perillas; aqui se reparte lo demas:
// el transporte, PROG CHANGE, los pads en modo CC, las perillas de la XS-10, la consola y la B-16.
#include "app/MainComponent.h"
#include "app/MachineTabs.h"

namespace syntri
{
using namespace juce; using Mpk = xstudio::MpkMini;

void MainComponent::startMpk()
{
    mpk = std::make_unique<xstudio::MpkInbox>(); mpk->onKnob = [this] (int k, float v) { mpkKnob (k, v); }; mpk->onTransport = [this] (int b) { mpkButton (b); }; mpk->onProgram = [this] (int p) { mpkProgram (p); };
    struct Watch : Timer { MainComponent& o; explicit Watch (MainComponent& m) : o (m) { startTimerHz (10); } void timerCallback() override { o.mpkMachine = o.visibleMachine(); } }; mpkWatch = std::make_unique<Watch> (*this); asrMidi.mpkOwner = this;
}
// hilo MIDI. Devuelve si el mensaje ya se atendio; si no, m puede haber cambiado (pads en modo CC, pads de un sinte)
bool MainComponent::mpkTake (MidiMessage& m)
{
    const int f = mpkMachine.load(); if (f < 0) return false; const bool tapeTab = f == kTape || f == kDesk;
    if (mpk->take (m, f == 0 || tapeTab, f == 0 || f == 1 || f == 3 || f == 6 || tapeTab)) return true;
    MidiMessage n; if (Mpk::padAsCc (m, n)) m = n; const int played = tapeTab && tape != nullptr ? tape->feederIndex : f; if (m.isNoteOnOrOff() && m.getChannel() == 10 && (played == 4 || played == 5)) m.setChannel (1); return false;
}
void MainComponent::mpkKnob (int k, float v)
{
    const int f = visibleMachine();
    if (f == kDesk && tape != nullptr) { tape->desk.put ("fad" + String (k + 1), v); return; } if (f == kTape && tape != nullptr) { tape->proc.put ("vol" + String (k + 1), v * 1.25f); return; }
    if (f != 0 || asrRoom == nullptr || asrHost == nullptr) return; auto& p = asrRoom->getPanel(); auto* h = asrHost.get();
    auto arrows = [this, h, k, v] (int less, int more, int range) { const int n = mpk->nudge (k, v, range); for (int i = 0; i < jmin (4, std::abs (n)); ++i) { const int c = n < 0 ? less : more; Timer::callAfterDelay (1 + i * 260, [h, c] { h->button (c, true); }); Timer::callAfterDelay (130 + i * 260, [h, c] { h->button (c, false); }); } };
    // volumen, DATA ENTRY, modulacion, presion, doblar, flechas arriba y abajo, flechas a los lados, instrumento
    switch (k) { case 0: p.setControl (0, v); break; case 1: p.setControl (1, v); break; case 2: p.setControl (3, v); break; case 3: h->midiFromHost (MidiMessage::channelPressureChange (1, roundToInt (v * 127)), 2); break; case 4: p.setControl (2, v); break; case 5: arrows (0x0b, 0x0a, 24); break; case 6: arrows (0x10, 0x11, 24); break; default: if (const int n = jmin (7, (int) (v * 8)); n != mpkInstrument) mpkProgram (n); }
}
void MainComponent::mpkButton (int b)
{
    if (studio_ != nullptr && studio_->active.load()) { if (b >= Mpk::Stop) studioTransport (b == Mpk::Stop ? 0 : b == Mpk::Play ? 1 : 3); return; }
    const int f = visibleMachine(); if (f < 0) return;
    if (f == kTape || f == kDesk) { if (tape == nullptr) return; auto& t = tape->proc; using C = b16::Command; t.press (b == Mpk::Rewind ? C::rewind : b == Mpk::Forward ? C::forward : b == Mpk::Stop ? C::stop : b == Mpk::Play ? C::play : C::record); if (b == Mpk::Record) t.press (C::play); return; }
    if (f >= 7 && f < kTape) { if (auto& r = roms[(size_t) f - 7]; r != nullptr && r->proc->running()) r->proc->button (b); return; }
    if (f == 2 && mpc != nullptr && b < Mpk::Stop) { mpc->midi.addMessageToQueue (MidiMessage (0xb0, 115 + b, 127, Time::getMillisecondCounterHiRes() * 0.001)); return; }
    if (f == 6 && b < Mpk::Stop) { auto& k = king->proc; const int n = k.editPattern() + (b == Mpk::Rewind ? -1 : 1); if (isPositiveAndBelow (n, (int) k.project().pats.size())) k.choosePattern (n); return; }
    if (f == 3) { auto& p = xs81->proc; auto tap = [&p] (Xs81Key k, int at) { Timer::callAfterDelay (at, [&p, k] { p.keyDown (k); }); Timer::callAfterDelay (at + 90, [&p, k] { p.keyUp (k); }); }; if (b == Mpk::Record) { p.keyDown (xs81keys::record); tap (xs81keys::play, 90); Timer::callAfterDelay (260, [&p] { p.keyUp (xs81keys::record); }); } else tap (b == Mpk::Rewind ? xs81keys::left : b == Mpk::Forward ? xs81keys::right : xs81keys::play, 1); return; }
    if (f == 1) { auto& p = xs12->proc; if (b < Mpk::Stop) { const auto k = b == Mpk::Rewind ? sp12keys::left : sp12keys::right; p.keyDown (k); Timer::callAfterDelay (90, [&p, k] { p.keyUp (k); }); } else p.transport (b != Mpk::Stop, b == Mpk::Record); return; }
    if (b >= Mpk::Stop) machineTransport (f, b == Mpk::Stop ? 0 : b == Mpk::Play ? 1 : 3);
}
// PROG CHANGE en los pads: instrumento de la XS-10, banco de la XS-12, secuencia de la XS-81 y de la Kingston, pista de la cinta lista para grabar
void MainComponent::mpkProgram (int n)
{
    const int f = visibleMachine();
    if (f == 0 && asrHost != nullptr) { static constexpr int track[8] = { 0x02, 0x08, 0x0e, 0x14, 0x04, 0x22, 0x1c, 0x16 }; mpkInstrument = n & 7; auto* h = asrHost.get(); const int c = track[mpkInstrument]; h->button (c, true); Timer::callAfterDelay (120, [h, c] { h->button (c, false); }); }
    else if (f == 1) { auto& p = xs12->proc; const int times = ((n & 3) - p.currentBank() + 4) & 3; for (int i = 0; i < times; ++i) { Timer::callAfterDelay (1 + i * 240, [&p] { p.keyDown (sp12keys::select); }); Timer::callAfterDelay (100 + i * 240, [&p] { p.keyUp (sp12keys::select); }); } }
    else if (f == 3) { auto& p = xs81->proc; const int d[2] { jlimit (0, 99, n + 1) / 10, jlimit (0, 99, n + 1) % 10 }; for (int i = 0; i < 2; ++i) { const auto k = xs81keys::digit (d[i]); Timer::callAfterDelay (1 + i * 220, [&p, k] { p.keyDown (k); }); Timer::callAfterDelay (90 + i * 220, [&p, k] { p.keyUp (k); }); } }
    else if (f == 6) { auto& k = king->proc; if (isPositiveAndBelow (n, (int) k.project().pats.size())) k.choosePattern (n); }
    else if ((f == kTape || f == kDesk) && tape != nullptr) { const String id ("arm" + String ((n & 15) + 1)); tape->proc.put (id, tape->proc.on (id) ? 0.0f : 1.0f); }
}

//============================================================ prueba (XSTUDIO_STUDIO_TEST=mpk,2,10...): los 16 pads, las perillas, el transporte y PROG CHANGE de cada maquina, mirando lo que suena y lo que cambia en su panel
void MainComponent::mpkSelfTest()
{
    struct Pump : Thread { MainComponent& o; std::atomic<float> top { 0 }; explicit Pump (MainComponent& m) : Thread ("audio"), o (m) {} ~Pump() override { stopThread (3000); }
        void run() override { AudioBuffer<float> b (2, 480); double next = Time::getMillisecondCounterHiRes(); while (! threadShouldExit()) { b.clear(); if (auto* a = o.engine.getAuxSource()) { a->takeInput (nullptr, 0, 480, 48000); a->addTo (b, 480, 48000); } top = jmax (top.load(), b.getMagnitude (0, 480)); next += 10; const double w = next - Time::getMillisecondCounterHiRes(); if (w > 0) wait ((int) w); else if (w < -200) next = Time::getMillisecondCounterHiRes(); } } };
    struct Test : Timer
    {
        MainComponent& o; Pump pump; StringArray list; int at = 0, step = -1, wait = 0; Image before; String line; bool loading = false;
        Test (MainComponent& m, StringArray l) : o (m), pump (m), list (l) { pump.startThread (Thread::Priority::highest); startTimer (20); }
        Image shot() { if (list[at].getIntValue() == 2) { const File f ("/tmp/sn/raiz.png"); f.deleteFile(); ChildProcess c; c.start ("import -window root /tmp/sn/raiz.png"); c.waitForProcessToFinish (4000); auto i = ImageFileFormat::loadFrom (f); return i; }      // la MPC3000 dibuja en su propia ventana
            if (auto* r = o.machineRoom()) { auto i = r->createComponentSnapshot (r->getLocalBounds().withTrimmedTop (jmin (70, r->getHeight() / 8)), true, 0.5f); return i; } return {}; }
        int differs (const Image& a, const Image& b) { if (! a.isValid() || ! b.isValid() || a.getBounds() != b.getBounds()) return -1; int n = 0; for (int y = 0; y < a.getHeight(); y += 2) for (int x = 0; x < a.getWidth(); x += 2) { const auto p = a.getPixelAt (x, y), q = b.getPixelAt (x, y); if (std::abs (p.getRed() - q.getRed()) + std::abs (p.getGreen() - q.getGreen()) + std::abs (p.getBlue() - q.getBlue()) > 40) ++n; } return n; }
        void send (const MidiMessage& m) { o.injectMidiForTests (m); }
        void timerCallback() override
        {
            if (--wait > 0) return; if (loading) { loading = false; if (auto* h = o.asrHost.get()) { std::printf ("dice: %s, volumen %.2f, enchufada %d, [%s]\n", h->news().toRawUTF8(), o.asrRoom->getPanel().control (0), (int) (o.engine.getAuxSource() == &o.asrAux), h->panel().screenText().c_str()); h->button (0x02, true); Timer::callAfterDelay (120, [h] { h->button (0x02, false); }); } wait = 40; return; } if (at >= list.size()) { stopTimer(); pump.stopThread (3000); JUCEApplicationBase::quit(); return; } const int f = list[at].getIntValue(); ++step;
            if (f == 7 && step == 87) { step = 88; wait = 250; return; } if (step == 0) { std::printf ("== %s\n", o.machineTabs != nullptr ? o.machineTabs->names[f] : "?"); if (f == 0) o.studioWake (0); if (f == kTape || f == kDesk) o.showTape (f == kDesk, false); else o.showMachine (f); o.asrAux.tmp.setSize (2, 4096); wait = f == 2 || f == 0 ? 2500 : f == 6 ? 600 : 500; line = "  pads:"; if (f == 0) { loading = true; const auto c = File ("/tmp/sn/tono.wav"); Timer::callAfterDelay (45000, [this, c] { o.asrHost->soundToInstrument (0, c); }); wait = 3400; } return; }
            if (f == 7 && (step > 80 || step % 3 == 0)) { static String was; auto* q = dynamic_cast<M1Processor*> (o.roms[0]->proc.get()); const String t = String (q->m.text (0)) + "|" + String (q->m.text (1)); if (t != was) { was = t; std::printf ("    %d %s\n", step, t.toRawUTF8()); } }
            const int p = step - 1; if (p < 48) { const int n = p / 3; if (p % 3 == 0) { pump.top = 0; send (MidiMessage::noteOn (10, 36 + n, (uint8) 110)); wait = 10; } else if (p % 3 == 1) { send (MidiMessage::noteOff (10, 36 + n)); wait = 6; } else { line << (pump.top.load() > 0.004f ? " si" : " NO"); wait = 6; } if (p == 47) { std::printf ("%s\n", line.toRawUTF8()); line = "  perillas:"; } return; }
            const int k = step - 49; if (k < 24) { const int n = k / 3; if (k % 3 == 0) { before = shot(); send (MidiMessage::controllerEvent (1, 70 + n, 20)); wait = 20; } else if (k % 3 == 1) { for (int v : { 60, 100 }) send (MidiMessage::controllerEvent (1, 70 + n, v)); wait = 45; } else { { auto now = shot(); line << " K" << (n + 1) << "=" << differs (before, now); if (f < 3) { File p ("/tmp/sn/k" + String (f) + "_" + String (n + 1) + ".png"); p.deleteFile(); FileOutputStream os (p); if (now.isValid()) PNGImageFormat().writeImageToStream (now, os); } } send (MidiMessage::controllerEvent (1, 70 + n, n == 0 ? 100 : 64)); wait = 40; } if (k == 23) { std::printf ("%s\n", line.toRawUTF8()); line = "  botones:"; } return; }
            const int b = step - 73; static const int order[5] { 1, 0, 3, 2, 4 }; if (b < 10) { const int c = order[b / 2]; if (b % 2 == 0) { before = shot(); send (MidiMessage::controllerEvent (1, 115 + c, 127)); send (MidiMessage::controllerEvent (1, 115 + c, 0)); wait = 45; } else { line << " " << Mpk::names()[c] << "=" << differs (before, shot()); wait = 10; } return; }
            const int q = step - 83; if (q == 0) { before = shot(); send (MidiMessage::controllerEvent (1, 117, 127)); wait = 60; return; } if (q == 1) { before = shot(); send (MidiMessage::programChange (10, 2)); wait = 60; return; } if (q == 2) { line << " PROG=" << differs (before, shot()); pump.top = 0; send (MidiMessage::controllerEvent (10, 18, 100)); wait = 15; return; }
            if (f == 2 && q < 15) { static float v[4][3]; const int b = (q - 3) / 3, w2 = (q - 3) % 3; if (w2 == 0) { send (MidiMessage::programChange (10, b)); wait = 60; } else if (w2 == 1) { pump.top = 0; send (MidiMessage::noteOn (10, 38, (uint8) 110)); wait = 15; } else { v[b][0] = pump.top.load(); send (MidiMessage::noteOff (10, 38)); shot().isValid(); File ("/tmp/sn/raiz.png").copyFileTo (File ("/tmp/sn/banco" + String (b) + ".png")); line << " banco " << String::charToString ((juce_wchar) ('A' + b)) << "=" << String (v[b][0], 3); wait = 30; } return; }
            send (MidiMessage::controllerEvent (10, 18, 0)); line << " pad en modo CC " << (pump.top.load() > 0.004f ? "si" : "NO"); std::printf ("%s\n", line.toRawUTF8()); std::fflush (stdout); step = -1; ++at; wait = 20;
        }
    };
    // XSTUDIO_STUDIO_TEST=mpkmira,2: deja la maquina puesta y va diciendo cuanto suena, para probarla con el raton
    struct Watch : Timer { MainComponent& o; Pump pump; Watch (MainComponent& m, int f) : o (m), pump (m) { if (f == 0) o.studioWake (0); o.showMachine (f); if (SystemStats::getEnvironmentVariable ("XSTUDIO_FAKE_AUDIO", {}).isEmpty()) pump.startThread (Thread::Priority::highest); startTimer (500); } void timerCallback() override { std::printf ("suena %.3f\n", pump.top.exchange (0)); if (const auto e = SystemStats::getEnvironmentVariable ("XSTUDIO_NOTAS", {}); e.isNotEmpty()) { static int k = 0; const auto l = StringArray::fromTokens (e, ",", {}); if (k > 60 && k % 4 == 0) { const int n = l[(k / 4) % l.size()].getIntValue(); o.injectMidiForTests (MidiMessage::noteOn (10, n, (uint8) 110)); } if (k > 60 && k % 4 == 2) o.injectMidiForTests (MidiMessage::noteOff (10, l[((k - 2) / 4) % l.size()].getIntValue())); ++k; } std::fflush (stdout); } };
    if (const auto e = SystemStats::getEnvironmentVariable ("XSTUDIO_STUDIO_TEST", {}); e.startsWith ("mpkmira")) { static std::unique_ptr<Watch> w; w = std::make_unique<Watch> (*this, e.fromFirstOccurrenceOf (",", false, false).getIntValue()); return; }
    auto v = StringArray::fromTokens (SystemStats::getEnvironmentVariable ("XSTUDIO_STUDIO_TEST", {}), ",", ""); v.remove (0); static std::unique_ptr<Test> t; t = std::make_unique<Test> (*this, v); struct Drop : DeletedAtShutdown { std::unique_ptr<Test>& p; explicit Drop (std::unique_ptr<Test>& q) : p (q) {} ~Drop() override { p.reset(); } }; ignoreUnused (new Drop (t));
}
}
