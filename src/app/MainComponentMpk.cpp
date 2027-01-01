// El MPK mini (y controladores parecidos) en todas las maquinas de estudio. Las pestanas de RomStudio (7 en adelante) y la MPC3000 atienden ellas mismas sus perillas; aqui se reparte lo demas:
// el transporte, PROG CHANGE, los pads en modo CC, las perillas de la XS-10, la consola y la B-16.
#include "app/MainComponent.h"
#include "app/MachineTabs.h"
#include "../../plugins/RomStudio/src/plugin/Tr707Rhythms.h"

namespace syntri
{
using namespace juce; using Mpk = xstudio::MpkMini;

static int padNote (int f, int note)
{
    static constexpr int8_t to[2][5][2] = { { { 43, 35 }, { 44, 54 }, { 47, 56 }, { 0, 0 }, { 0, 0 } }, { { 40, 68 }, { 43, 63 }, { 47, 62 }, { 50, 67 }, { 37, 65 } } };
    if (f == 8 || f == 9) for (auto& t : to[f - 8]) if (t[0] != 0 && t[0] == note) return t[1]; return note;
}
// hilo MIDI. Devuelve si el mensaje ya se atendio; si no, m puede haber cambiado (pads en modo CC, pads de un sinte)
bool MainComponent::mpkTake (MidiMessage& m)
{
    const int f = mpkMachine.load(); if (f < 0) return false; const bool tapeTab = f == kTape || f == kDesk;
    if (Mpk::padFunction (m) == 7) { if (m.getControllerValue() == 0) return true; m = MidiMessage::allNotesOff (1); return false; }      // CALLAR
    // los 16 pads llegan a TODOS los sonidos de las dos cajas de ritmos: las notas que en el General MIDI repiten sonido van a los que faltan
    if (m.isNoteOnOrOff() && m.getChannel() == 10) m.setNoteNumber (padNote (f, m.getNoteNumber()));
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
    const int f = visibleMachine(); if (f == mpkBankOf && n < 16 && (f == 3 || f == 6)) n += mpkBankNow * 16;
    if (f == 0 && asrHost != nullptr) { static constexpr int track[8] = { 0x02, 0x08, 0x0e, 0x14, 0x04, 0x22, 0x1c, 0x16 }; mpkInstrument = n & 7; auto* h = asrHost.get(); const int c = track[mpkInstrument]; h->button (c, true); Timer::callAfterDelay (120, [h, c] { h->button (c, false); }); }
    else if (f == 1) { auto& p = xs12->proc; const int times = ((n & 3) - p.currentBank() + 4) & 3; for (int i = 0; i < times; ++i) { Timer::callAfterDelay (1 + i * 240, [&p] { p.keyDown (sp12keys::select); }); Timer::callAfterDelay (100 + i * 240, [&p] { p.keyUp (sp12keys::select); }); } }
    else if (f == 3) { auto& p = xs81->proc; const int d[2] { jlimit (0, 99, n + 1) / 10, jlimit (0, 99, n + 1) % 10 }; for (int i = 0; i < 2; ++i) { const auto k = xs81keys::digit (d[i]); Timer::callAfterDelay (1 + i * 220, [&p, k] { p.keyDown (k); }); Timer::callAfterDelay (90 + i * 220, [&p, k] { p.keyUp (k); }); } }
    else if (f == 6) { auto& k = king->proc; if (isPositiveAndBelow (n, (int) k.project().pats.size())) k.choosePattern (n); }
    else if ((f == kTape || f == kDesk) && tape != nullptr) { const String id ("arm" + String ((n & 15) + 1)); tape->proc.put (id, tape->proc.on (id) ? 0.0f : 1.0f); }
}

// banco de sonidos anterior o siguiente: pads 6 y 7 en modo CC, o los botones de la franja de teclas. Despues, PROG CHANGE elige dentro de ese banco
void MainComponent::mpkBank (int by)
{
    const int f = visibleMachine(); if (f < 0 || f == kTape || f == kDesk) return; if (f != mpkBankOf) { mpkBankOf = f; mpkBankNow = 0; }
    auto step = [&] (int count) { return mpkBankNow = (mpkBankNow + by + count) % jmax (1, count); };
    if (f >= 7) { if (auto& r = roms[(size_t) f - 7]; r != nullptr && r->proc->running()) r->proc->bankStep (by); return; }
    if (f == 0) mpkProgram ((jmax (0, mpkInstrument) + by + 8) & 7); else if (f == 1) mpkProgram ((xs12->proc.currentBank() + by + 4) & 3);
    else if (f == 2 && mpc != nullptr) mpc->midi.addMessageToQueue (MidiMessage::programChange (10, step (4)).withTimeStamp (Time::getMillisecondCounterHiRes() * 0.001));
    else if (f == 3) { step (6); mpkProgram (0); }
    else if (f == 4) { const int n = step (8) * 8; xs50->midi.addMessageToQueue (MidiMessage::programChange (1, n).withTimeStamp (Time::getMillisecondCounterHiRes() * 0.001)); }
    else if (f == 5) { auto& p = xs01->proc; const int all = p.getNumPrograms(); p.loadPreset (jmin (all - 1, step ((all + 15) / 16) * 16)); }
    else if (f == 6) { const int all = (int) king->proc.project().pats.size(); step (jmax (1, (all + 15) / 16)); mpkProgram (0); }
}
bool MainComponent::mpkSeen (MidiMessage& m)      // hilo MIDI: las perillas de cualquier MPK pasan a CC 70-77 y se apunta lo que llega
{
    auto& l = mpkLive; const int was = m.isController() ? m.getControllerNumber() : -1; if (mpkMachine.load() >= 0 && xstudio::MpkMap::get().translate (m)) { l.cc = was; ++l.count; return true; }
    if (m.isNoteOn()) { l.vel[(size_t) m.getNoteNumber()] = m.getVelocity(); l.note = m.getNoteNumber(); l.velocity = m.getVelocity(); l.channel = m.getChannel(); ++l.count; }
    else if (m.isNoteOff()) { l.vel[(size_t) m.getNoteNumber()] = 0; ++l.count; }
    else if (m.isController() && m.getControllerNumber() < 120) { l.cc = was; l.knob = Mpk::knob (m); l.value = m.getControllerValue(); ++l.count; } return false;
}
// lo que mueve cada perilla en cada maquina (el orden de las pestanas)
const char* const* MainComponent::knobNames (int f)
{
    static const char* const n[21][8] = {
        { "Volumen", "DATA ENTRY", "Modulacion", "Presion", "Doblar", "Flechas arriba/abajo", "Flechas a los lados", "Instrumento" },
        { "Slider 1", "Slider 2", "Slider 3", "Slider 4", "Slider 5", "Slider 6", "Slider 7", "Slider 8" },
        { "Volumen", "Rueda DATA", "NOTE VARIATION", "Compas << >>", "Paso < >", "Cursor a los lados", "Cursor arriba/abajo", "Banco de pads" },
        { "BASS", "SNARE", "HI-HAT", "TOMS 1-3", "TOMS 4-6", "CYMBAL", "PERC 1", "PERC 2" },
        { "Corte", "Resonancia", "Ataque", "Caida", "Reverb", "Chorus", "Balance de tonos", "Volumen" },
        { "Corte", "Resonancia", "Envolvente del filtro", "Ataque", "Decay", "Sustain", "Release", "Velocidad del LFO" },
        { "Mando 1 del sonido", "Mando 2 del sonido", "Mando 3 del sonido", "Mando 9 del sonido", "Volumen del canal", "Envio al delay", "Envio a la reverb", "Efecto maestro" },
        { "Volumen", "VALUE", "Joystick arriba", "Joystick abajo (filtro)", "Presion", "Pagina", "UP / DOWN", "Programa" },
        { "Nivel BASS DRUM", "Nivel SNARE", "Nivel LOW TOM", "Nivel MID TOM", "Nivel HI TOM", "Nivel RIM / COWBELL", "Nivel CLAP / TAMB", "Nivel HI-HAT" },
        { "Volumen", "VALUE", "Cursor", "TEMPO", "MIX", "TUNE", "VOICE", "SWING" },
        { "Volumen", "Rueda DATA", "NOTE VARIATION", "Nivel de grabacion", "Contraste", "Cursor a los lados", "Cursor arriba/abajo", "Tempo" },
        { "Volumen", "Panorama", "Control A", "Control B", "Control C", "Control D", "Rueda DATA", "Preset" },
        { "Volumen", "Modulacion", "Panorama", "Expresion", "Cursor", "Valor", "Parte", "Patch" },
        { "Volumen", "DATA ENTRY", "Modulacion", "Soplido", "Portamento", "Doblar", "Pedal", "Voz" },
        { "Volumen", "Rueda DATA", "Control A", "Control B", "Control C", "Control D", "Panorama", "Preset" },
        { "Volumen", "Rueda", "REALTIME 1", "REALTIME 2", "REALTIME 3", "REALTIME 4", "VALUE", "Sonido" },
        { "Volumen", "DATA", "Modulacion", "Filtro", "Resonancia", "Presion", "Afinacion", "Preset" },
        { "Volumen", "Slider A", "Slider B", "Slider C", "Slider D", "Modulacion", "Filtro", "Preset" },
        { "Q-Link 1", "Q-Link 2", "Q-Link 3", "Q-Link 4", "FADER asignable", "Envio a FX 1", "Envio a FX 2", "Volumen" },
        { "Volumen pista 1", "Volumen pista 2", "Volumen pista 3", "Volumen pista 4", "Volumen pista 5", "Volumen pista 6", "Volumen pista 7", "Volumen pista 8" },
        { "Fader 1", "Fader 2", "Fader 3", "Fader 4", "Fader 5", "Fader 6", "Fader 7", "Fader 8" } };
    return n[jlimit (0, 20, f)];
}

//============================================================ la franja de teclas bajo la barra GRABAR: que nota toca el controlador, con que fuerza, que sonido es y que mueve cada perilla
struct MainComponent::NoteStrip : public Component, public SettableTooltipClient, private Timer
{
    MainComponent& o; uint32 shown = 0; int machine = -2; bool closed = false; TextButton less { "BANCO -" }, more { "BANCO +" }, setup { "MPK..." }, fold { "x" };
    explicit NoteStrip (MainComponent& m) : o (m)
    {
        closed = file().existsAsFile(); setOpaque (true); less.setTooltip ("Banco de sonidos anterior (en la MPK: pad 6 en modo CC)"); more.setTooltip ("Banco de sonidos siguiente (en la MPK: pad 7 en modo CC). Con PROG CHANGE los 16 pads eligen dentro del banco"); setup.setTooltip ("Que hace cada pad y cada perilla en esta maquina, y aprender las perillas de otro controlador"); fold.setTooltip ("Esconder las teclas");
        less.onClick = [this] { o.mpkBank (-1); }; more.onClick = [this] { o.mpkBank (1); }; setup.onClick = [this] { o.mpkWindow(); }; fold.onClick = [this] { hide (true); }; for (auto* b : { &less, &more, &setup, &fold }) { addAndMakeVisible (b); b->setWantsKeyboardFocus (false); } startTimerHz (30);
    }
    static File file() { return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("XStudio").getChildFile ("teclas-ocultas.txt"); }
    void hide (bool b) { closed = b; if (b) { file().getParentDirectory().createDirectory(); file().replaceWithText ("1"); } else file().deleteFile(); o.resized(); repaint(); }
    void resized() override { for (auto* b : { &less, &more, &setup, &fold }) b->setVisible (! closed); auto r = getLocalBounds().reduced (6, 7); fold.setBounds (r.removeFromRight (24)); r.removeFromRight (6); setup.setBounds (r.removeFromRight (62)); r.removeFromRight (6); more.setBounds (r.removeFromRight (70)); r.removeFromRight (4); less.setBounds (r.removeFromRight (70)); }
    void timerCallback() override { if (! isVisible()) return; const auto n = o.mpkLive.count.load(); const int f = o.visibleMachine(); if (n == shown && f == machine) return; shown = n; machine = f; repaint(); }
    void mouseDown (const MouseEvent&) override { if (closed) hide (false); }
    String sound (int note, int channel) const
    {
        const int f = machine; if (f >= 7 && f < kTape && o.roms[(size_t) f - 7] != nullptr) if (const auto s = o.roms[(size_t) f - 7]->proc->soundOf (channel == 10 ? padNote (f, note) : note); s.isNotEmpty()) return s;
        if (channel == 10 && note >= 36 && note < 52) { const int p = note - 36; return f == 1 ? "PAD " + String (p % 8 + 1) : "PAD " + String (p < 8 ? "A" : "B") + String (p % 8 + 1); } return {};
    }
    void paint (Graphics& g) override
    {
        g.fillAll (Colour (0xff15171a)); g.setColour (Colour (0xff2c3036)); g.fillRect (0, getHeight() - 1, getWidth(), 1); const auto& l = o.mpkLive; const Colour cyan (0xff27b7e8);
        if (closed) { g.setColour (Colour (0xff8a9099)); g.setFont (theme::uiFont (10.5f)); g.drawText ("Ver las teclas del controlador", getLocalBounds(), Justification::centred); return; }
        const int right = less.getX() - 8, text = jlimit (300, 470, getWidth() / 3), kw = right - text - 8; Rectangle<float> k (6, 4, (float) kw, (float) getHeight() - 9);
        // 5 octavas: Do1 (36) a Do6 (96), con las notas en la numeracion de la MPK
        static constexpr int first = 36, last = 96; auto black = [] (int n) { const int c = n % 12; return c == 1 || c == 3 || c == 6 || c == 8 || c == 10; }; int whites = 0; for (int n = first; n <= last; ++n) whites += ! black (n); const float w = k.getWidth() / (float) whites; std::array<float, 128> x {}; int i = 0;
        auto label = [] (int n) { return MidiMessage::getMidiNoteName (n, true, true, 3); };
        for (int n = first; n <= last; ++n) { if (black (n)) { x[(size_t) n] = k.getX() + (float) i * w - w * 0.3f; continue; } const Rectangle<float> r (k.getX() + (float) i++ * w, k.getY(), w - 1, k.getHeight()); const bool on = l.vel[(size_t) n].load() > 0; g.setColour (on ? cyan : Colour (0xffe9e6de)); g.fillRoundedRectangle (r, 2); if (on || n % 12 == 0) { g.setColour (Colours::black.withAlpha (on ? 0.95f : 0.6f)); g.setFont (FontOptions (on ? 12.0f : 10.0f, Font::bold)); g.drawText (label (n), r.expanded (6, 0).withTop (r.getBottom() - 14), Justification::centred); } }
        for (int n = first; n <= last; ++n) if (black (n)) { const Rectangle<float> r (x[(size_t) n], k.getY(), w * 0.6f, k.getHeight() * 0.6f); const bool on = l.vel[(size_t) n].load() > 0; g.setColour (on ? cyan : Colour (0xff17181b)); g.fillRoundedRectangle (r, 1.5f); g.setColour (Colours::black); g.drawRoundedRectangle (r, 1.5f, 0.8f); if (on) { g.setFont (FontOptions (10.0f, Font::bold)); g.setColour (Colours::black); g.drawText (label (n), r.expanded (8, 0).withTop (r.getY() + 2).withHeight (12), Justification::centred); } }
        // arriba la nota; abajo la perilla
        Rectangle<int> t (kw + 14, 3, text - 8, getHeight() - 7); auto top = t.removeFromTop (t.getHeight() / 2); g.setFont (theme::uiFont (14.0f, true)); const int n = l.note.load();
        if (n < 0) { g.setColour (Colour (0xff8a9099)); g.drawFittedText ("Toca el controlador: aqui se ve la nota y el sonido", top, Justification::centredLeft, 1, 0.7f); }
        else { StringArray held; for (int q = 0; q < 128; ++q) if (l.vel[(size_t) q].load() > 0) held.add (label (q)); g.setColour (held.isEmpty() ? Colour (0xffc9ccd2) : cyan.brighter (0.3f)); String s = held.size() > 1 ? held.joinIntoString (" ") : label (n) + "   nota " + String (n) + "   fuerza " + String (l.velocity.load()); if (const auto q = sound (n, l.channel.load()); q.isNotEmpty()) s << "   " << q; g.drawFittedText (s, top, Justification::centredLeft, 1, 0.6f); }
        g.setFont (theme::uiFont (12.5f)); const int c = l.knob.load(); if (c >= 0 && machine >= 0) { g.setColour (Colour (0xffffb03a)); g.drawFittedText ("K" + String (c + 1) + "   " + knobNames (machine)[c] + "   " + String (roundToInt ((float) l.value.load() / 1.27f)) + " %", t, Justification::centredLeft, 1, 0.7f); } else { g.setColour (Colour (0xff6f757e)); g.drawFittedText (l.cc.load() >= 0 ? "Control " + String (l.cc.load()) + " = " + String (l.value.load()) : "Perillas K1 - K8", t, Justification::centredLeft, 1, 0.7f); }
    }
};
int MainComponent::stripH() const { return noteStrip == nullptr ? 0 : static_cast<NoteStrip&> (*noteStrip).closed ? 16 : 46; }

// ventana MPK...: el mapa de la maquina a la vista y como aprender otras perillas
void MainComponent::mpkWindow()
{
    struct View : Component, private Timer
    {
        MainComponent& o; TextButton learn, factory { "De fabrica (CC 70-77)" }; explicit View (MainComponent& m) : o (m) { for (auto* b : { &learn, &factory }) addAndMakeVisible (b); learn.onClick = [] { auto& k = xstudio::MpkMap::get(); k.step() >= 0 ? k.cancel() : k.learn(); }; factory.onClick = [] { xstudio::MpkMap::get().factory(); }; setSize (660, 560); startTimerHz (12); }
        void timerCallback() override { const int s = xstudio::MpkMap::get().step(); learn.setButtonText (s >= 0 ? "Cancelar" : "Aprender mis perillas"); repaint(); } void resized() override { learn.setBounds (20, getHeight() - 44, 190, 30); factory.setBounds (220, getHeight() - 44, 190, 30); }
        void paint (Graphics& g) override
        {
            g.fillAll (Colour (0xff17191c)); const int f = jmax (0, o.visibleMachine()); auto& map = xstudio::MpkMap::get(); auto r = getLocalBounds().reduced (20, 14); g.setColour (Colours::white); g.setFont (theme::uiFont (18.0f, true)); g.drawText (String ("MPK mini en la ") + (o.machineTabs != nullptr ? o.machineTabs->names[f] : ""), r.removeFromTop (28), Justification::centredLeft);
            const int step = map.step(); g.setFont (theme::uiFont (13.5f)); g.setColour (step >= 0 ? Colour (0xffffb03a) : Colour (0xffa5abb4)); g.drawFittedText (step >= 0 ? "Gira ahora la perilla K" + String (step + 1) + " (y despues las siguientes, en orden)" : map.own() ? "Usando las perillas que aprendi de tu controlador" : "Perillas de fabrica: se reconocen las de la mk2, la mk3 y la Plus", r.removeFromTop (24), Justification::centredLeft, 1); r.removeFromTop (6);
            for (int i = 0; i < 8; ++i) { auto c = r.withTrimmedTop (i / 4 * 74).withHeight (68).withWidth ((r.getWidth() - 30) / 4).translated (i % 4 * ((r.getWidth() - 30) / 4 + 10), 0); const bool now = o.mpkLive.knob.load() == i; g.setColour (now ? Colour (0xff3b3322) : Colour (0xff23262a)); g.fillRoundedRectangle (c.toFloat(), 5); g.setColour (now ? Colour (0xffffb03a) : Colour (0xff27b7e8)); g.setFont (theme::uiFont (14.0f, true)); g.drawText ("K" + String (i + 1), c.reduced (9, 6), Justification::topLeft); g.setColour (Colour (0xff7d838c)); g.setFont (theme::uiFont (11.5f)); g.drawText ("CC " + String (map.code (i)), c.reduced (9, 7), Justification::topRight); g.setColour (Colours::white); g.setFont (theme::uiFont (13.5f)); g.drawFittedText (knobNames (f)[i], c.reduced (9, 6).withTrimmedTop (18), Justification::centredLeft, 2, 0.8f); }
            r.removeFromTop (158); static const char* const rows[][2] = { { "Pads (notas)", "Tocan los sonidos de la maquina. A = pads 1-8, B = pads 9-16" }, { "Pads en PROG CHANGE", "Eligen sonido, patron o programa 1-16 dentro del banco" }, { "Pads en CC, banco A", "1 <<    2 >>    3 STOP    4 PLAY    5 REC    6 BANCO -    7 BANCO +    8 CALLAR" }, { "Pads en CC, banco B", "Tocan como notas" }, { "Teclas y joystick", "Notas, doblar y modulacion" }, { "Ultimo mensaje", "" } };
            for (int i = 0; i < 6; ++i) { auto l = r.removeFromTop (30); g.setColour (Colour (0xff27b7e8)); g.setFont (theme::uiFont (13.0f, true)); g.drawFittedText (rows[i][0], l.removeFromLeft (168), Justification::centredLeft, 1); String t (rows[i][1]); if (i == 5) { const auto& v = o.mpkLive; const int n = v.note.load(), c = v.cc.load(); t = n >= 0 ? "Nota " + String (n) + " (canal " + String (v.channel.load()) + ", fuerza " + String (v.velocity.load()) + ")" : "Ninguna nota todavia"; if (c >= 0) t << "     CC " << c << " = " << v.value.load(); } g.setColour (Colour (0xffd5d8dd)); g.setFont (theme::uiFont (13.0f)); g.drawFittedText (t, l, Justification::centredLeft, 1, 0.75f); }
        }
    };
    struct Window : DocumentWindow { explicit Window (MainComponent& m) : DocumentWindow ("Controlador MPK mini", Colour (0xff17191c), DocumentWindow::closeButton) { setUsingNativeTitleBar (true); setContentOwned (new View (m), true); centreAroundComponent (&m, getWidth(), getHeight()); setVisible (true); setAlwaysOnTop (true); } void closeButtonPressed() override { setVisible (false); } };
    if (mpkDialog == nullptr) mpkDialog = std::make_unique<Window> (*this); else mpkDialog->setVisible (true); mpkDialog->toFront (true);
}

void MainComponent::startMpk()
{
    mpk = std::make_unique<xstudio::MpkInbox>(); mpk->onKnob = [this] (int k, float v) { mpkKnob (k, v); }; mpk->onTransport = [this] (int b) { mpkButton (b); }; mpk->onProgram = [this] (int p) { mpkProgram (p); }; mpk->onBank = [this] (int by) { mpkBank (by); };
    struct Watch : Timer { MainComponent& o; explicit Watch (MainComponent& m) : o (m) { startTimerHz (10); } void timerCallback() override { o.mpkMachine = o.visibleMachine(); } }; mpkWatch = std::make_unique<Watch> (*this); asrMidi.mpkOwner = this; noteStrip = std::make_unique<NoteStrip> (*this); addChildComponent (*noteStrip);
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
            const int q = step - 83; if (q == 0) { before = shot(); send (MidiMessage::controllerEvent (1, 117, 127)); wait = 60; return; } if (q == 1) { before = shot(); send (MidiMessage::programChange (10, 2)); wait = 60; return; } if (q == 2) { line << " PROG=" << differs (before, shot()); pump.top = 0; send (MidiMessage::controllerEvent (10, 26, 100)); wait = 15; return; }
            if (f == 2 && q < 15) { static float v[4][3]; const int b = (q - 3) / 3, w2 = (q - 3) % 3; if (w2 == 0) { send (MidiMessage::programChange (10, b)); wait = 60; } else if (w2 == 1) { pump.top = 0; send (MidiMessage::noteOn (10, 38, (uint8) 110)); wait = 15; } else { v[b][0] = pump.top.load(); send (MidiMessage::noteOff (10, 38)); shot().isValid(); File ("/tmp/sn/raiz.png").copyFileTo (File ("/tmp/sn/banco" + String (b) + ".png")); line << " banco " << String::charToString ((juce_wchar) ('A' + b)) << "=" << String (v[b][0], 3); wait = 30; } return; }
            send (MidiMessage::controllerEvent (10, 26, 0)); line << " pad en modo CC " << (pump.top.load() > 0.004f ? "si" : "NO"); std::printf ("%s\n", line.toRawUTF8()); std::fflush (stdout); step = -1; ++at; wait = 20;
        }
    };
    // XSTUDIO_STUDIO_TEST=mpkmira,2: deja la maquina puesta y va diciendo cuanto suena, para probarla con el raton
    struct Watch : Timer { MainComponent& o; Pump pump; Watch (MainComponent& m, int f) : o (m), pump (m) { if (f == 0) o.studioWake (0); o.showMachine (f); if (SystemStats::getEnvironmentVariable ("XSTUDIO_FAKE_AUDIO", {}).isEmpty()) pump.startThread (Thread::Priority::highest); startTimer (500); } void timerCallback() override { std::printf ("suena %.3f\n", pump.top.exchange (0)); if (const auto e = SystemStats::getEnvironmentVariable ("XSTUDIO_NOTAS", {}); e.isNotEmpty()) { static int k = 0; const auto l = StringArray::fromTokens (e, ",", {}); if (k > 60 && k % 4 == 0) { const int n = l[(k / 4) % l.size()].getIntValue(); o.injectMidiForTests (MidiMessage::noteOn (10, n, (uint8) 110)); } if (k > 60 && k % 4 == 2) o.injectMidiForTests (MidiMessage::noteOff (10, l[((k - 2) / 4) % l.size()].getIntValue())); ++k; } std::fflush (stdout); } };
    // XSTUDIO_STUDIO_TEST=mpk707: la TR-707 por dentro: ritmos de los cuatro grupos y del cartucho, grabar tocando con los 16 pads, y escribir por pasos eligiendo el sonido
    struct Rhythm707 : Thread
    {
        MainComponent& o; Pump pump; explicit Rhythm707 (MainComponent& m) : Thread ("707"), o (m), pump (m) { o.showMachine (8); pump.startThread (Priority::highest); startThread(); } ~Rhythm707() override { stopThread (2000); }
        void gui (std::function<void()> f) { WaitableEvent e; MessageManager::callAsync ([&] { f(); e.signal(); }); e.wait (4000); }
        String row (Tr707Processor& d, int p) { String t; const auto* q = d.bankMemory (d.bankNow()); for (int k = 0; k < 16; ++k) { int n = 0; for (int i = 0; i < 16; ++i) { const auto c = tr707::cell (p, i, k); n = n * 2 + ((q[c.at] & c.bit) != 0); } if (n) t << String::charToString ((juce_wchar) tr707::kSounds[k].letter) << String::toHexString (n).toUpperCase().paddedLeft ('0', 4) << " "; } return t.trim(); }
        void run() override
        {
            sleep (9000); auto& d = *dynamic_cast<Tr707Processor*> (o.roms[1]->proc.get()); std::printf ("707 %s\n", d.status().toRawUTF8());
            for (int bank : { 0, 1 }) { if (SystemStats::getEnvironmentVariable ("CORTO", {}).isNotEmpty()) break; gui ([&] { d.bank (bank); }); sleep (2500); for (int p : { 0, 5, 17, 24, 34, 40, 51, 63 }) { gui ([&] { d.pattern (p); }); sleep (900); gui ([&] { d.transport (true); }); sleep (300); d.heard = 0; pump.top = 0; sleep (3300); std::printf ("banco %d(%d) patron %d(%d) %s: %s suenan %04x nivel %.2f\n", bank, d.bankNow(), p, d.patternNow(), tr707::kRhythms[p].name, row (d, p).toRawUTF8(), (unsigned) d.heard.load(), pump.top.load()); std::fflush (stdout); gui ([&] { d.transport (false); }); sleep (500); } }
            gui ([&] { d.bank (0); }); sleep (2500); gui ([&] { d.pattern (47); }); sleep (900); { const ScopedLock l (d.lock); auto* q = d.bankMemory (0); for (int i = 0; i < 16; ++i) for (int k = 0; k < 16; ++k) { const auto c = tr707::cell (47, i, k); q[c.at] &= (uint8) ~c.bit; } }
            gui ([&] { d.mode (Tr707Processor::TapWrite, true); }); sleep (1500); std::printf ("grabando tocando: legend6 %d corre %d patron %d\n", (int) d.m.legend (6), (int) d.m.running(), d.patternNow());
            for (int n = 36; n < 52; ++n) { o.injectMidiForTests (MidiMessage::noteOn (10, n, (uint8) 100)); sleep (60); o.injectMidiForTests (MidiMessage::noteOff (10, n)); sleep (130); } sleep (300); std::printf ("grabado con los 16 pads: %s\n", row (d, 47).toRawUTF8()); gui ([&] { d.transport (false); }); sleep (600);
            gui ([&] { d.mode (Tr707Processor::Playing, false); }); sleep (3000); gui ([&] { d.pattern (46); }); sleep (1500); { const ScopedLock l (d.lock); auto* q = d.bankMemory (0); for (int i = 0; i < 16; ++i) for (int k = 0; k < 16; ++k) { const auto c = tr707::cell (46, i, k); q[c.at] &= (uint8) ~c.bit; } }
            gui ([&] { d.mode (Tr707Processor::StepWrite, true); }); sleep (3000); std::printf ("por pasos: legend5 %d corre %d patron %d\n", (int) d.m.legend (5), (int) d.m.running(), d.patternNow()); for (int n = 36; n < 52; ++n) { o.injectMidiForTests (MidiMessage::noteOn (10, n, (uint8) 100)); sleep (60); o.injectMidiForTests (MidiMessage::noteOff (10, n)); sleep (900); gui ([&] { d.step (n - 36, true); }); sleep (120); gui ([&] { d.step (n - 36, false); }); sleep (200); } std::printf ("por pasos, cada pad elige su sonido: %s\n", row (d, 46).toRawUTF8());
            std::printf ("copia al banco 3: %s\n", d.copyBank (0, 2).toRawUTF8()); std::fflush (stdout); gui ([] { JUCEApplicationBase::quit(); });
        }
    };
    if (SystemStats::getEnvironmentVariable ("XSTUDIO_STUDIO_TEST", {}) == "mpk707") { static std::unique_ptr<Rhythm707> w; w = std::make_unique<Rhythm707> (*this); return; }
    if (const auto e = SystemStats::getEnvironmentVariable ("XSTUDIO_STUDIO_TEST", {}); e.startsWith ("mpkmira")) { static std::unique_ptr<Watch> w; w = std::make_unique<Watch> (*this, e.fromFirstOccurrenceOf (",", false, false).getIntValue()); return; }
    auto v = StringArray::fromTokens (SystemStats::getEnvironmentVariable ("XSTUDIO_STUDIO_TEST", {}), ",", ""); v.remove (0); static std::unique_ptr<Test> t; t = std::make_unique<Test> (*this, v); struct Drop : DeletedAtShutdown { std::unique_ptr<Test>& p; explicit Drop (std::unique_ptr<Test>& q) : p (q) {} ~Drop() override { p.reset(); } }; ignoreUnused (new Drop (t));
}
}
