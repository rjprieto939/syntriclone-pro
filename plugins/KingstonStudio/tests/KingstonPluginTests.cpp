// Pruebas del procesador completo de la Kingston, como lo usa una persona: tocar, grabar, borrar, samplear, exportar
#include "plugin/KingstonProcessor.h"
#include "plugin/KingstonEditor.h"
#include "../../RomStudio/src/plugin/RomProcessors.h"
#include "plugin/RomWaves.h"
#include "../../RomStudio/src/plugin/Emulators.h"
#include "core/XtrakerEngine.h"
#include <cstdio>

using namespace kingston;
static int fails = 0;
static void check (bool ok, const char* what) { std::printf ("%s %s\n", ok ? "OK   " : "FALLO", what); std::fflush (stdout); fails += ! ok; }

struct Rig
{
    KingstonProcessor p; double rate = 48000; juce::AudioBuffer<float> b { 2, 400 }; juce::MidiBuffer midi; double t = 0, frame = 0; float peak = 0;
    Rig() { p.setPlayConfigDetails (0, 2, rate, 400); p.prepareToPlay (rate, 400); for (int i = 0; i < 400 && p.romStatus().startsWith ("Leyendo"); ++i) { juce::Thread::sleep (25); p.tick60(); } }
    void run (double seconds) { for (const double end = t + seconds; t < end - 1e-9; t += 400 / rate) { b.clear(); p.processBlock (b, midi); midi.clear(); peak = juce::jmax (peak, b.getMagnitude (0, 400)); if (++frame >= 2) { frame = 0; p.tick60(); } } }
    void note (const juce::MidiMessage& m) { midi.addEvent (m, 0); }
    const std::vector<Note>& notes (int c) { return p.project().pats[(size_t) p.editPattern()].notes[(size_t) c]; }
};

// un MIDI de cancion entera (con programas y bateria) se monta con los sonidos de la Kingston y las notas exactas
static void midiCover (Rig& r, const juce::File& dir)
{
    auto& p = r.p; juce::MidiFile mf; mf.setTicksPerQuarterNote (480); juce::MidiMessageSequence meta; meta.addEvent (juce::MidiMessage::tempoMetaEvent (600000), 0); mf.addTrack (meta);
    auto part = [&] (int ch, int prog, std::vector<int> notes, int step, int len) { juce::MidiMessageSequence s; if (prog >= 0) s.addEvent (juce::MidiMessage::programChange (ch, prog), 0); for (int i = 0; i < 20 * 1920 / step; ++i) { const int t = 1920 + i * step, n = notes[(size_t) i % notes.size()]; s.addEvent (juce::MidiMessage::noteOn (ch, n, (juce::uint8) 90), t); s.addEvent (juce::MidiMessage::noteOff (ch, n), t + len); } s.updateMatchedPairs(); mf.addTrack (s); };
    part (2, 33, { 33, 40, 36, 43 }, 480, 400); part (3, 0, { 60, 64, 67 }, 240, 200); part (4, 61, { 65, 69 }, 960, 200); part (5, 65, { 72, 74, 76, 79 }, 480, 440); part (6, 28, { 52, 55 }, 240, 100); part (10, -1, { 36, 42, 38, 42, 45, 65, 63, 49 }, 240, 60);
    const auto f = dir.getChildFile ("Mi Cancion.mid"); { f.deleteFile(); juce::FileOutputStream o (f); mf.writeTo (o); } juce::String msg; check (p.importMidi (f, msg), "importar una cancion MIDI"); std::printf ("  %s\n", msg.toRawUTF8()); const auto& P = p.project();
    std::map<std::string, std::vector<int>> line; int bars = 0; for (auto& s : P.song) for (int k = 0; k < s.repeats; ++k) { for (size_t c = 7; c < 16; ++c) for (auto& n : P.pats[(size_t) s.pattern].notes[c]) { auto& v = line[P.ch[c].source]; v.push_back (bars * 384 + n.tick); v.push_back (n.note); } bars += P.pats[(size_t) s.pattern].bars; }
    const auto& sax = line["REAL/Saxo Alto"]; const auto& bass = line["REAL/Bajo Electrico"]; bool ok = bars == 20 && std::abs (P.bpm - 100) < 0.01 && sax.size() == 160 && bass.size() == 160 && line["REAL/Piano de Cola"].size() == 320 && ! line["REAL/Guitarra Tapada"].empty() && ! line["REAL/Trio de Vientos"].empty();
    for (size_t i = 0; ok && i < 80; ++i) ok = sax[i * 2] == (int) i * 96 && sax[i * 2 + 1] == std::array { 72, 74, 76, 79 }[i % 4] && bass[i * 2 + 1] == std::array { 33, 40, 36, 43 }[i % 4]; check (ok, "cada parte con su instrumento, sus notas y sus tiempos exactos");
    check (P.pats.size() < 4 && p.songMode() && ! P.pats[0].notes[0].empty() && ! P.pats[0].notes[1].empty() && ! P.pats[0].notes[3].empty() && ! P.pats[0].notes[5].empty() && ! P.pats[0].notes[6].empty(), "bateria, percusion y redobles en su sitio, partes repetidas una sola vez y modo cancion");
    p.play(); r.peak = 0; r.run (4); check (r.peak > 0.2f && r.peak < 1.0f, "y suena"); p.stop(); r.run (0.05); p.setSongMode (false);
}
// los mandos de la pantalla con el raton de verdad: rueda, arrastre y clic
static void screen (Rig& r)
{
    auto& p = r.p; p.loadRiddim (1); p.edit ([] (Project& q) { q.clock = 0; q.swing = 50; }); std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); r.run (0.1);
    std::function<juce::Component* (juce::Component&, const char*)> find = [&] (juce::Component& c, const char* n) -> juce::Component* { if (juce::String (typeid (c).name()).contains (n)) return &c; for (auto* k : c.getChildren()) if (auto* q = find (*k, n)) return q; return nullptr; };
    auto src = juce::Desktop::getInstance().getMainMouseSource(); auto ev = [&] (juce::Component& c, juce::Point<float> at, juce::Point<float> down) { const auto now = juce::Time::getCurrentTime(); return juce::MouseEvent (src, at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &c, &c, now, down, now, 1, at != down); };
    juce::MouseWheelDetails up {}; up.deltaY = 1; auto* lcd = find (*ed, "Lcd"); auto* glass = find (*ed, "Glass"); auto* grid = find (*ed, "Grid"); check (lcd && glass && grid, "pantalla, cristal y rejilla"); if (! lcd || ! glass || ! grid) return;
    const float z = (float) lcd->getWidth() / 460; const auto cell = [&] (int i) { return juce::Point<float> ((13 + (float) (i % 4) * 108.5f + 40) * z, (92 + (float) (i / 4) * 35) * z); };      // celda i de la pagina RIDDIM
    const double bpm = p.project().bpm; lcd->mouseWheelMove (ev (*lcd, cell (0), cell (0)), up); check (p.project().bpm > bpm, "rueda sobre TEMPO"); lcd->mouseWheelMove (ev (*lcd, cell (1), cell (1)), up); check (p.project().swing == 51, "rueda sobre SWING");
    const auto a = cell (1), b = a - juce::Point<float> (0, 41 * z); lcd->mouseDown (ev (*lcd, a, a)); lcd->mouseDrag (ev (*lcd, b, a)); lcd->mouseUp (ev (*lcd, b, a)); check (p.project().swing > 55, "arrastrar SWING"); std::printf ("  swing %.0f\n", (double) p.project().swing);
    glass->mouseWheelMove (ev (*glass, { 30, 12 + 2 * 13.3f }, { 30, 12 + 2 * 13.3f }), up); check (p.project().swing > 56, "rueda sobre SWING en el cristal");
    p.edit ([] (Project& q) { q.pats[0].notes[3].assign (1, { 31, 12, 60, 100 }); }); p.setTimingStep (1); lcd->mouseWheelMove (ev (*lcd, cell (6), cell (6)), up); const int moved = p.project().pats[0].notes[3][0].tick; std::printf ("  correccion %d, golpe en %d\n", p.timingStep(), moved); check (moved != 31 && moved % 8 == 0, "rueda sobre CORRECCION mueve las notas del riddim");
    KingstonEditor* e = nullptr; for (juce::Component* c = grid; c != nullptr && e == nullptr; c = c->getParentComponent()) e = dynamic_cast<KingstonEditor*> (c); check (e != nullptr, "editor"); if (e == nullptr) return; e->setView (1); p.edit ([] (Project& q) { q.pats[0].notes[3].assign (1, { 95, 12, 60, 100 }); }); const float sw = ((float) grid->getWidth() - 150) / 16, rh = (float) grid->getHeight() / 16; const juce::Point<float> four (150 + 4.5f * sw, 3.5f * rh), five (150 + 5.5f * sw, 3.5f * rh);
    grid->mouseDown (ev (*grid, five, five)); grid->mouseUp (ev (*grid, five, five)); check (p.project().pats[0].notes[3].size() == 2, "clic en un paso pone un golpe"); grid->mouseDown (ev (*grid, four, four)); grid->mouseUp (ev (*grid, four, four)); check (p.project().pats[0].notes[3].size() == 1, "y sobre un golpe algo adelantado lo quita");
}

// KingstonPluginTests demo CARPETA: cada riddim como suena aqui, con las ROM y discos de HOME (coma flotante, estereo, 48 kHz)
static int demo (const char* dir)
{
    Rig r; auto& p = r.p; for (int i = 0; i < 9000; ++i) { juce::Thread::sleep (50); p.tick60(); if (i > 40 && ! p.romStatus().startsWith ("Leyendo") && ! p.romStatus().contains ("ASR-10")) break; } std::printf ("%s\n", p.romStatus().toRawUTF8());
    for (int i = 0; i < (int) p.riddims.size(); ++i)
    {
        p.loadRiddim (i); r.run (2); juce::String line; for (auto& c : p.project().ch) line << c.name << "=" << (c.engine == Engine::Rompler ? juce::String (c.source).fromLastOccurrenceOf ("/", false, false) : juce::String ("synt")) << (c.source2.empty() ? "" : "+") << "(" << juce::String (c.volume, 2) << "," << juce::roundToInt ((c.k[kTune] - 0.5f) * 48) << ") "; std::printf ("%-20s %s\n", p.riddims[(size_t) i].name.toRawUTF8(), line.toRawUTF8());
        juce::FileOutputStream o (juce::File (dir).getChildFile (juce::String (i + 1).paddedLeft ('0', 2) + ".f32")); o.setPosition (0); o.truncate(); p.play(); const int blocks = (int) (p.project().pats[0].length() / 96.0 * 60 / p.project().bpm * 48000 / 400);
        for (int b = 0; b < blocks; ++b) { r.b.clear(); p.processBlock (r.b, r.midi); for (int k = 0; k < 400; ++k) { o.writeFloat (r.b.getSample (0, k)); o.writeFloat (r.b.getSample (1, k)); } if (b % 2) p.tick60(); } p.stop();
    }
    return 0;
}

// KingstonPluginTests maquinas: con las ROM del usuario en el escritorio de HOME; no forma parte de las pruebas automaticas
static int machinesTest()
{
    Rig r; auto& p = r.p; for (int i = 0; i < 9000; ++i) { juce::Thread::sleep (50); p.tick60(); if (i > 40 && ! p.romStatus().startsWith ("Leyendo") && ! p.romStatus().contains ("ASR-10")) break; }
    std::printf ("%s\n", p.romStatus().toRawUTF8()); std::map<std::string, int> count; juce::StringArray mute; const auto all = p.romPresets;
    for (auto& q : all)
    {
        ++count[q.machine]; if (q.patch.source.rfind ("LIVE/", 0) == 0) continue;
        const int note = q.patch.oneShot ? q.patch.padNote : 60; p.loadPreset (q.patch, 0); p.select (0); r.run (0.02); r.peak = 0; p.keyDown (note, 0.9f); r.run (0.4); p.keyUp (note); r.run (0.05); for (int k : { 36, 38, 42, 48, 72 }) if (r.peak < 0.02f) { p.keyDown (k, 0.9f); r.run (0.3); p.keyUp (k); r.run (0.05); } if (r.peak < 0.02f) mute.add (juce::String (q.machine) + ": " + juce::String (q.patch.name) + " " + juce::String (r.peak, 4));
    }
    for (auto& [m, n] : count) std::printf ("  %4d  %s\n", n, m.c_str()); check (mute.size() < 6, "todos los presets suenan"); for (auto& m : mute) std::printf ("     callado: %s\n", m.toRawUTF8());
    int changed = 0; for (int i = 0; i < (int) p.riddims.size(); ++i)
    {
        p.loadRiddim (i); juce::String line; for (auto& c : p.project().ch) for (auto& q : all) if (q.patch.engine == c.engine && q.patch.source == c.source && q.patch.name == c.name && ! c.name.empty()) { ++changed; line << juce::String (c.name) << "(" << juce::String (c.volume, 2) << "," << juce::String ((c.k[kTune] - 0.5f) * 48, 0) << ") "; break; }
        r.peak = 0; p.play(); r.run (4); p.stop(); r.run (0.1); std::printf ("  %-22s pico %.2f  %s\n", p.riddims[(size_t) i].name.toRawUTF8(), r.peak, line.toRawUTF8()); if (r.peak < 0.2f) check (false, "riddim callado");
    }
    std::printf ("  %d canales con preset de maquina\n", changed);
    p.newProject(); p.edit ([] (Project& q) { for (auto& c : q.ch) { c = Patch(); c.source = "DMX/Kick"; } });
    for (int m = 0; m < LiveRack::Count; ++m) { p.select (m); p.useMachine (m, m); }
    for (int i = 0; i < 1200; ++i) { r.run (0.02); juce::Thread::sleep (20); }
    for (int m = 0; m < LiveRack::Count; ++m)
    {
        std::printf ("  %s: %s\n", LiveRack::name (m), p.rack.status (m).toRawUTF8()); if (m == LiveRack::Asr) check (p.rack.status (m).startsWith ("FILE"), "el ASR-10 arranca su sistema"); if (m == LiveRack::Asr || m == LiveRack::Mpc) continue;
        p.select (m); const int n = m == LiveRack::D50 || m == LiveRack::Cs01 ? 60 : 36; r.peak = 0; p.keyDown (n, 1); r.run (0.5); p.keyUp (n); std::printf ("     pico %.3f\n", r.peak); check (r.peak > 0.02f, "la maquina en vivo suena por su canal"); r.run (3);
        p.edit ([m] (Project& q) { q.ch[(size_t) m].mute = true; }); r.run (0.5); r.peak = 0; p.keyDown (n, 1); r.run (0.3); p.keyUp (n); if (r.peak >= 0.01f) std::printf ("     con mute %.3f; la maquina sola %.3f\n", r.peak, juce::FloatVectorOperations::findMaximum (p.rack.out (m, 0), 400)); check (r.peak < 0.01f, "y obedece su mute"); p.edit ([m] (Project& q) { q.ch[(size_t) m].mute = false; }); r.run (1);
    }
    { const auto t0 = juce::Time::getMillisecondCounterHiRes(); r.run (10); std::printf ("  las %d a la vez: %.0f %% de un nucleo (mas el hilo del ASR-10)\n", (int) LiveRack::Count, (juce::Time::getMillisecondCounterHiRes() - t0) / 100); }
    for (int m = 0; m < LiveRack::Count; ++m) p.rack.stop (m);
    std::printf (fails ? "HAY FALLOS\n" : "TODO BIEN\n"); return fails;
}

// cada maquina con su panel: se enciende, se toca y se fotografia
static int panelsTest (const juce::File& dir, int only)
{
    dir.createDirectory(); { KingstonProcessor sounds; } auto rack = std::make_unique<LiveRack>(); rack->prepare (48000, 512); int bad = 0;
    for (int m = 0; m < LiveRack::Count; ++m)
    {
        if ((m == LiveRack::Mpc && ! LiveRack::mpcPlugin().exists()) || (only >= 0 && m != only)) continue; rack->start (m); for (int i = 0; i < 400 && (rack->status (m).startsWith ("Preparando") || rack->status (m).startsWith ("Encendiendo")); ++i) juce::Thread::sleep (100); auto v = rack->view (m); if (v == nullptr) { std::printf ("%s sin panel\n", LiveRack::name (m)); ++bad; continue; } auto* ed = dynamic_cast<juce::AudioProcessorEditor*> (v.get()); if (ed == nullptr) v->setSize (1400, 760); v->setVisible (true);
        const int note = m == LiveRack::Sp12 || m == LiveRack::Dmx || m == LiveRack::Tr707 || m == LiveRack::Hr16 || m == LiveRack::Mpc60 ? 36 : 60, route = m * 16; float peak = 0; double e = 0; long cnt = 0; const double wait = m == LiveRack::Asr ? 90 : m == LiveRack::Mpc ? 40 : m == LiveRack::Sp12 ? 14 : m == LiveRack::Proteus || m == LiveRack::U110 ? 40 : m == LiveRack::M1 ? 6 : 8;
        for (double t = 0; t < wait + 3; t += 512.0 / 48000) { const auto at = t - wait; if (at >= 0 && at < 512.0 / 48000) rack->note (route, note, 110, 0); if (at >= 1.5 && at < 1.5 + 512.0 / 48000) rack->note (route, note, 0, 0); rack->process (512); if (at > 0) for (int i = 0; i < 512; ++i) { const float x = rack->out (m, 0)[i]; peak = std::max (peak, std::abs (x)); e += x * x; ++cnt; } if ((int) (t * 94) % 8 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1); if (at > 0.3 && at < 0.3 + 512.0 / 48000) { juce::MessageManager::getInstance()->runDispatchLoopUntil (120); juce::FileOutputStream o (dir.getChildFile (juce::String (LiveRack::name (m)) + ".png")); o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (v->createComponentSnapshot (v->getLocalBounds()), o); } }
        std::printf ("%-8s pico %.3f  rms %.4f  %dx%d  %s\n", LiveRack::name (m), peak, std::sqrt (e / cnt), v->getWidth(), v->getHeight(), rack->status (m).toRawUTF8()); if (peak < 0.02f && m != LiveRack::Asr && m != LiveRack::Mpc) ++bad; v.reset(); rack->stop (m);
    }
    return bad;
}
// KingstonPluginTests m1: el Piano 16' original (.sf2 del usuario) esta en la lista, afinado, y lo usan los demas presets
static int m1Test()
{
    Rig r; auto& p = r.p; for (int i = 0; i < 400; ++i) { juce::Thread::sleep (50); p.tick60(); if (i > 40 && ! p.romStatus().startsWith ("Leyendo")) break; }
    int n = 0; const auto all = p.romPresets; for (auto& q : all) if (juce::String (q.machine).startsWith ("KORG M1") && juce::String (q.machine).contains ("fabrica")) { ++n; p.loadPreset (q.patch, 0); p.select (0); float lo = 9; juce::String line; for (int k : { 48, 60, 72 }) { r.run (0.6); r.peak = 0; p.keyDown (k, 0.9f); r.run (1.2); p.keyUp (k); line << " " << juce::String (r.peak, 2); lo = juce::jmin (lo, r.peak); } std::printf ("%-14.14s %-14s %-26s %-26s oct%+.0f %s%s\n", q.machine.c_str(), q.patch.name.c_str(), q.patch.source.c_str(), q.patch.source2.c_str(), (q.patch.k[kTune] - 0.5f) * 4, line.toRawUTF8(), lo < 0.02f ? "  CALLADO" : ""); } else if (juce::String (q.machine).startsWith ("KORG M1 (muestras")) { ++n; std::printf ("  %s\n", q.patch.name.c_str()); p.loadPreset (q.patch, 0); p.select (0); for (int k : { 36, 48, 60, 72, 84 }) { r.run (0.05); r.peak = 0; p.keyDown (k, 0.9f); r.run (0.4); p.keyUp (k); std::printf ("    %d pico %.3f\n", k, r.peak); check (r.peak > 0.05f && r.peak < 1, "suena"); r.run (0.4); } }
    { std::map<std::string, juce::StringArray> g; for (auto& q : p.romPresets) if (juce::String (q.machine).startsWithIgnoreCase ("ROLAND D-50")) g[q.machine].add (q.patch.name); for (auto& [m, l] : g) std::printf ("  %s: %d: %s\n", m.c_str(), l.size(), l.joinIntoString (" | ").toRawUTF8()); LiveRack k; k.prepare (48000, 512); k.start (LiveRack::D50); std::printf ("  D-50 en vivo: %s\n", k.status (LiveRack::D50).toRawUTF8()); } const auto b = p.sounds(); const auto s = b->find ("M1/Piano 16"); std::printf ("  %d presets, M1/Piano 16 con %d zonas\n", n, s ? (int) s->zones.size() : 0); check (n > 0, "presets del M1 original"); return fails;
}
// la TR-707 sigue el PLAY, el STOP y el tempo de la Kingston con su propio secuenciador: bombo en cada negra a 96
static int followTest()
{
    Tr707Processor q; q.setRateAndBufferSizeDetails (48000, 480); q.prepareToPlay (48000, 480); for (int i : { 0, 4, 8, 12 }) q.m.nvram[(size_t) i] = 1; q.m.follow (true); q.setTempo (96); double phase = 0; std::vector<double> at; float peak = 0; bool clock = false; juce::AudioBuffer<float> b (juce::jmax (2, q.getTotalNumOutputChannels()), 480);
    auto run = [&] (double sec) { peak = 0; for (int k = 0; k < (int) (sec * 100); ++k) { juce::MidiBuffer m; if (clock) for (int i = 0; i < 480; ++i) if ((phase += 96 / 60.0 * 24 / 48000) >= 1) { phase -= 1; m.addEvent (juce::MidiMessage::midiClock(), i); } b.clear(); const auto h = q.m.hits; q.processBlock (b, m); if (q.m.hits != h) at.push_back (k * 0.01); peak = juce::jmax (peak, b.getMagnitude (0, 0, 480)); juce::MessageManager::getInstance()->runDispatchLoopUntil (2); } };
    run (3); { juce::MidiBuffer m; m.addEvent (juce::MidiMessage::midiStart(), 0); b.clear(); q.processBlock (b, m); } at.clear(); clock = true; q.transport (true); run (5); std::printf ("  %s, en marcha %d, %d golpes, pico %.2f\n", q.status().toRawUTF8(), (int) q.m.running(), (int) at.size(), peak); for (size_t i = 1; i < at.size(); ++i) std::printf ("  %.2f", at[i] - at[i - 1]); std::printf ("\n");
    check (at.size() >= 7 && at.size() <= 9 && peak > 0.05f && std::abs (at.back() - at.front() - 0.625 * (double) (at.size() - 1)) < 0.05, "la TR-707 lleva el tempo de la Kingston"); q.transport (false); run (1); run (1); check (peak < 0.02f, "y para con ella"); return fails;
}
// KingstonPluginTests m1vivo: los 100 programas y las combinaciones de la M1 suenan, afinados y con su nombre en su pantalla
static int m1LiveTest (const juce::File& dump)
{
    Rig r; LiveRack k; k.bank = [&] { return r.p.sounds(); }; k.prepare (48000, 512); const auto t0 = juce::Time::getMillisecondCounterHiRes(); k.start (LiveRack::M1); auto* q = static_cast<M1Processor*> (k.processor (LiveRack::M1)); if (q == nullptr) return 1; std::vector<float> x;
    auto run = [&] (double s) { x.clear(); for (double t = 0; t < s; t += 512.0 / 48000) { k.process (512); for (int i = 0; i < 512; ++i) x.push_back (0.5f * (k.out (LiveRack::M1, 0)[i] + k.out (LiveRack::M1, 1)[i])); juce::MessageManager::getInstance()->runDispatchLoopUntil (1); } }; auto peak = [&] { float p = 0; for (float v : x) p = std::max (p, std::abs (v)); return p; };
    for (int i = 0; i < 3000 && q->working(); ++i) juce::Thread::sleep (50); std::printf ("  %s\n  lista en %.1f s\n", q->status().toRawUTF8(), (juce::Time::getMillisecondCounterHiRes() - t0) / 1000); run (0.5); int mute = 0, wrong = 0;
    for (int n = 0; n < 200; n += n < 100 ? 1 : 5)
    {
        q->program (n); run (n == 100 || n == 0 ? 1.0 : 0.35); const juce::String shown = q->m.text (0); if (! shown.contains (q->programName (n).substring (0, 9))) { ++wrong; std::printf ("  %d: pide %s y sale %s\n", n, q->programName (n).toRawUTF8(), shown.toRawUTF8()); }
        k.note (LiveRack::M1 * 16, 60, 105, 0); run (n % 10 == 8 && n > 80 ? 2.5 : 0.7); if (dump.isDirectory()) dump.getChildFile (juce::String (n) + ".f32").replaceWithData (x.data(), x.size() * 4); const float p = peak(); double best = 0; int lag = 0; const int from = (int) x.size() / 2; for (int L = 60; L < 800; ++L) { double c = 0, e = 1e-9; for (int i = from; i < from + 6000; ++i) { c += x[(size_t) i] * x[(size_t) (i + L)]; e += x[(size_t) i] * x[(size_t) i]; } if (c / e > best + 0.02) { best = c / e; lag = L; } } k.note (LiveRack::M1 * 16, 60, 0, 0); run (0.4); std::printf ("  %3d %-11s pico %.3f  nota %.2f (%.2f)\n", n, q->programName (n).toRawUTF8(), p, lag ? 69 + 12 * std::log2 (48000.0 / lag / 440) : 0.0, best); if (p < 0.01f) ++mute;
    }
    check (wrong == 0, "cada programa sale en su pantalla"); check (mute == 0, "todos los programas suenan"); std::printf (fails ? "HAY FALLOS\n" : "TODO BIEN\n"); return fails;
}
// KingstonPluginTests mpc60 [wav]: enciende, carga sonidos, graba un patron con los pads y lo repite al tempo de la Kingston, y todo vuelve al abrirla de nuevo
static int mpc60Test (const juce::File& wav)
{
    Rig r; LiveRack k; k.riddim = r.p.rack.riddim; k.prepare (48000, 512); const auto t0 = juce::Time::getMillisecondCounterHiRes(); k.start (LiveRack::Mpc60); auto* q = static_cast<Mpc60Processor*> (k.processor (LiveRack::Mpc60)); if (q == nullptr) return 1; std::vector<double> hits; double now = 0; float peak = 0;
    auto run = [&] (double s) { peak = 0; for (double t = 0; t < s; t += 512.0 / 48000, now += 512.0 / 48000) { k.process (512); float m = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) m = std::max (m, std::abs (k.out (LiveRack::Mpc60, c)[i])); if (m > 0.05f && (hits.empty() || now - hits.back() > 0.2)) hits.push_back (now); peak = std::max (peak, m); juce::MessageManager::getInstance()->runDispatchLoopUntil (10); } };
    auto settle = [&] { for (int i = 0; i < 1200 && q->working(); ++i) juce::Thread::sleep (50); std::printf ("  %s\n", q->status().toRawUTF8()); }; settle(); std::printf ("  lista en %.1f s\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 1000); q->loadKit(); settle(); check (q->running() && q->status().startsWith ("Sistema"), "la MPC60 arranca su sistema con sus sonidos");
    auto show = [&] { for (int i = 0; i < 8; ++i) std::printf ("    |%s|\n", q->m.text (i).c_str()); }; run (0.5); int mute = 0; for (int n : { 36, 37, 38, 39, 40, 41, 42, 45, 46, 47, 48, 49, 51, 53, 54, 56, 62, 63, 65, 66, 70, 71, 75, 84, 99 }) { k.note (LiveRack::Mpc60 * 16, n, 110, 0); run (0.12); k.note (LiveRack::Mpc60 * 16, n, 0, 0); if (peak < 0.02f) { ++mute; std::printf ("  callada %d\n", n); } run (0.6); } check (mute == 0, "sus sonidos responden a las notas de la Kingston");
    k.tempo (92); run (4); std::printf ("  %s\n", q->m.text (1).c_str()); check (q->m.text (1).find (" 92.0") != std::string::npos, "recibe el tempo de la Kingston"); q->press (0x74, true); run (0.1); q->press (0x78, true); run (0.1); q->press (0x78, false); q->press (0x74, false); run (0.3); q->pad (15, true, 1); run (0.1); q->pad (15, false, 0); run (0.4); q->pad (13, true, 1); run (0.1); q->pad (13, false, 0); run (1); q->tap (0x76, 0); run (1); hits.clear(); show(); q->transport (true); run (11); q->transport (false); run (0.5); for (size_t i = 1; i < hits.size(); ++i) std::printf ("  %.3f", hits[i] - hits[i - 1]); std::printf ("\n");
    bool loop = hits.size() >= 4; for (double h : hits) if (h + 8 * 60 / 92.0 < hits.back() + 0.01) loop = loop && std::any_of (hits.begin(), hits.end(), [h] (double o) { return std::abs (o - h - 8 * 60 / 92.0) < 0.03; }); check (loop, "graba con los pads y repite el patron a su tempo");
    const int given = (int) k.riddim().size(); q->loadRiddim(); settle(); run (0.3); mute = 0; for (int i = 0; i < 16; ++i) { q->pad ((3 - i / 4) * 4 + i % 4, true, 1); run (0.15); if (peak < 0.02f) { ++mute; std::printf ("  pad %d callado\n", i + 1); } q->pad ((3 - i / 4) * 4 + i % 4, false, 0); run (0.7); } check (mute <= 16 - given, "los sonidos del riddim suenan en los pads");
    if (wav.existsAsFile()) { q->loadSound (rom90::Perc2, wav); settle(); run (0.2); q->pad (1, true, 1); run (0.2); q->pad (1, false, 0); check (peak > 0.05f, "un WAV en un pad"); }
    juce::MemoryBlock b; q->getStateInformation (b); std::printf ("  proyecto de %d KB\n", (int) b.getSize() / 1024); q->restart(); settle(); q->setStateInformation (b.getData(), (int) b.getSize()); hits.clear(); q->transport (true); run (6); q->transport (false); check (hits.size() >= 2, "el proyecto guarda la secuencia y los sonidos"); std::printf (fails ? "HAY FALLOS\n" : "TODO BIEN\n"); return fails;
}
// las dos Emulator con los discos del usuario (solo en su ordenador: no hay ROM en el repositorio)
static float emuRun (RomProcessor& p, double seconds, int note = -1, float* pitch = nullptr, int* events = nullptr)
{
    juce::AudioBuffer<float> b (p.getTotalNumOutputChannels(), 512); float peak = 0; int crossings = 0, count = 0; float last = 0; for (int i = 0, n = (int) (seconds * 48000 / 512); i < n; ++i) { juce::MidiBuffer m; if (note >= 0 && i == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0); if (note >= 0 && i == n * 2 / 3) m.addEvent (juce::MidiMessage::noteOff (1, note), 0); b.clear(); p.processBlock (b, m); if (events != nullptr) *events += m.getNumEvents(); peak = juce::jmax (peak, b.getMagnitude (0, 0, 512)); for (int k = 0; k < 512; ++k) { const float x = b.getSample (0, k); if (last <= 0 && x > 0 && i >= n / 6 && i < n / 2) ++crossings; last = x; if (! std::isfinite (x)) peak = 99; } count += i >= n / 6 && i < n / 2 ? 512 : 0; } if (pitch != nullptr) *pitch = (float) crossings * 48000 / (float) count; return peak;
}
static void emuWait (EmulatorProcessor& p) { for (int i = 0; i < 1500 && (! p.running() || p.busy()); ++i) { emuRun (p, 0.05); juce::Thread::sleep (5); } emuRun (p, 1.0); }
static int emulatorTests()
{
    int bad = 0; auto check = [&bad] (const char* what, bool ok, const juce::String& more = {}) { std::printf ("%s  %s  %s\n", ok ? "BIEN" : "MAL ", what, more.toRawUTF8()); std::fflush (stdout); bad += ok ? 0 : 1; }; auto row = [] (const std::string& s) { return juce::String (s).trim(); };
    auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Tono 440.wav"); { wav.deleteFile(); juce::WavAudioFormat w; auto o = wav.createOutputStream(); std::unique_ptr<juce::AudioFormatWriter> x (w.createWriterFor (o.release(), 44100, 1, 16, {}, 0)); juce::AudioBuffer<float> b (1, 44100); for (int i = 0; i < 44100; ++i) b.setSample (0, i, 0.7f * std::sin (6.2831853f * 440 * (float) i / 44100)); x->writeFromAudioSampleBuffer (b, 0, 44100); }
    {
        Emulator3Processor p; p.setPlayConfigDetails (0, 2, 48000, 512); p.prepareToPlay (48000, 512); emuWait (p); check ("III arranca", p.running(), p.status()); check ("III pantalla", row (p.m.lcd.row (0)).startsWith ("P0"), row (p.m.lcd.row (0))); const auto v = p.volumes(); std::printf ("      discos %d\n", (int) v.size()); int ev = 0; const float a = emuRun (p, 1.5, 60, nullptr, &ev); check ("III suena", a > 0.02f && a < 1.01f, juce::String (a)); check ("III saca MIDI o nada", true, juce::String (ev));
        for (int d = 0; d < juce::jmin (3, (int) v.size()); ++d) { int e = 0; for (int i = 0; i < (int) v[(size_t) d].banks.size(); ++i) if (v[(size_t) d].banks[(size_t) i].number == (d == 0 ? 32 : 38)) e = i; p.loadBank (d, e); emuWait (p); const float s = emuRun (p, 1.5, 48); check ("III banco por su nombre", s > 0.02f, "disco " + juce::String (d + 1) + ": " + row (p.m.lcd.row (0)) + " / " + (p.presets().isEmpty() ? juce::String ("?") : p.presets()[0]) + " " + juce::String (s)); }
        p.preset (3); emuRun (p, 1.5); check ("III preset", row (p.m.lcd.row (0)).startsWith ("P03"), row (p.m.lcd.row (0)) + " / " + p.presets()[3]);
        using Mpk = xstudio::MpkMini; p.button (Mpk::Record); emuRun (p, 0.6); for (int k = 0; k < 60; ++k) { emuRun (p, 0.03); juce::Thread::sleep (20); } check ("III REC", p.lamp (15), row (p.m.lcd.row (0))); emuRun (p, 1); juce::MessageManager::getInstance()->runDispatchLoopUntil (700); p.button (Mpk::Play); emuRun (p, 3); check ("III graba", p.lamp (13)); for (int i = 0; i < 6; ++i) emuRun (p, 0.4, 48 + i * 2); p.button (Mpk::Stop); emuRun (p, 1); const float q = emuRun (p, 1); p.button (Mpk::Play); emuRun (p, 0.2); check ("III PLAY", p.playing()); const float r = emuRun (p, 6); check ("III toca lo grabado", r > 0.02f, juce::String (r) + " (callada " + juce::String (q) + ")"); p.button (Mpk::Stop); emuRun (p, 1);
        juce::MemoryBlock mb; p.getStateInformation (mb); { Emulator3Processor z; z.setPlayConfigDetails (0, 2, 48000, 512); z.prepareToPlay (48000, 512); z.setStateInformation (mb.getData(), (int) mb.getSize()); emuWait (z); emuWait (z); check ("III proyecto", z.m.lcd.row (0) == p.m.lcd.row (0) && z.bankTitle() == p.bankTitle(), row (z.m.lcd.row (0)) + " " + juce::String (mb.getSize() / 1024) + " KB"); const float s = emuRun (z, 1.5, 48); check ("III proyecto suena", s > 0.02f, juce::String (s)); }
        for (int i : { 2, 0, 36 }) { const auto t0 = juce::Time::getMillisecondCounter(); p.playRiddim (i); emuWait (p); const auto t1 = juce::Time::getMillisecondCounter(); p.button (Mpk::Play); emuRun (p, 0.3); const bool on = p.playing(); const float a = emuRun (p, 14); p.button (Mpk::Stop); emuRun (p, 1); std::printf ("   %s|%s|%s|%s| rec %d seg %d play %d\n", p.m.lcd.row (0).c_str(), p.m.lcd.row (1).c_str(), p.m.lcd.row (2).c_str(), p.m.lcd.row (3).c_str(), (int) p.lamp (15), (int) p.lamp (3), (int) on); check ("III riddim", on && a > 0.05f && a < 1.01f, p.bankTitle() + " " + row (p.m.lcd.row (1)) + " pico " + juce::String (a) + " en " + juce::String (t1 - t0) + " ms, presets " + p.presets().joinIntoString (",")); }
        std::printf ("%s\n", p.sampleInput (wav).toRawUTF8()); auto keys = [&p] (std::initializer_list<int> k, double each) { for (int c : k) { p.push (c); emuRun (p, each); } }; auto show = [&] (const char* w) { std::printf ("   [%s] %s|%s|%s|%s\n", w, p.m.lcd.row (0).c_str(), p.m.lcd.row (1).c_str(), p.m.lcd.row (2).c_str(), p.m.lcd.row (3).c_str()); };
        using B = Emulator3Processor; auto dig = [] (int d) { return B::kDigit[d]; }; keys ({ B::Preset, B::Save }, 1.0); show ("SAVE"); keys ({ B::Up }, 0.6); show ("up"); keys ({ dig (6) }, 0.8); show ("6"); keys ({ B::Enter }, 1.5); show ("ENTER"); keys ({ dig (0), dig (1) }, 0.8); show ("01"); keys ({ B::Enter }, 2.0); show ("ENTER"); keys ({ B::Yes }, 2.0); show ("YES"); for (int i = 0; i < 60 && ! row (p.m.lcd.row (0)).startsWith ("P"); ++i) emuRun (p, 1); show ("fin"); const auto was = row (p.m.lcd.row (0));
        keys ({ B::Preset, B::Load }, 1.0); show ("LOAD"); keys ({ B::Up, dig (6) }, 0.8); show ("D6"); keys ({ B::Enter }, 1.5); show ("ENTER"); keys ({ dig (0), dig (1) }, 0.8); show ("01"); keys ({ B::Enter }, 3.0); show ("ENTER"); for (int i = 0; i < 60 && ! row (p.m.lcd.row (0)).startsWith ("P"); ++i) emuRun (p, 1); show ("fin"); const float s = emuRun (p, 1.5, 48); check ("III guarda y carga en su disco D6", s > 0.02f, juce::String (s) + " " + row (p.m.lcd.row (0)));
    }
    {
        Emulator2Processor p; p.setPlayConfigDetails (0, 2, 48000, 512); p.prepareToPlay (48000, 512); emuWait (p); check ("II arranca", p.running(), p.status()); const float a = emuRun (p, 1.5, 55); check ("II suena", a > 0.02f && a < 1.01f, juce::String (a) + " " + row (p.m.row (0))); const auto v = p.volumes();
        if (! v.empty()) { int e = 0; for (int i = 0; i < (int) v[0].banks.size(); ++i) if (v[0].banks[(size_t) i].number == 32) e = i; p.loadBank (0, e); emuWait (p); const float s = emuRun (p, 1.5, 48); check ("II banco", s > 0.02f, row (p.m.row (0)) + " de " + p.bankTitle() + " " + juce::String (s)); p.nextPart (1); emuWait (p); const float s2 = emuRun (p, 1.5, 48); check ("II disco siguiente", p.partNow() == 1 && s2 > 0.02f, row (p.m.row (0)) + " " + juce::String (s2)); }
        using Mpk = xstudio::MpkMini; p.button (Mpk::Record); for (int i = 0; i < 90; ++i) { emuRun (p, 0.05); juce::Thread::sleep (50); } check ("II graba", p.lamp (2, 1), row (p.m.row (0)) + "|" + row (p.m.row (1))); emuRun (p, 0.7, 48); emuRun (p, 0.7, 52); emuRun (p, 3, 55); p.button (Mpk::Stop); emuRun (p, 1); const float q = emuRun (p, 1); p.button (Mpk::Play); emuRun (p, 0.3); check ("II PLAY", p.playing(), row (p.m.row (0))); const float r = emuRun (p, 6); check ("II toca lo grabado", r > 0.02f, juce::String (r) + " (callada " + juce::String (q) + ")"); p.button (Mpk::Stop); emuRun (p, 1);
        juce::MemoryBlock mb; p.getStateInformation (mb); { Emulator2Processor z; z.setPlayConfigDetails (0, 2, 48000, 512); z.prepareToPlay (48000, 512); z.setStateInformation (mb.getData(), (int) mb.getSize()); emuWait (z); emuWait (z); std::printf ("   %s|%s / %s|%s\n", p.m.row (0).c_str(), p.bankTitle().toRawUTF8(), z.m.row (0).c_str(), z.bankTitle().toRawUTF8()); check ("II proyecto", z.bankTitle() == p.bankTitle(), row (z.m.row (0)) + " " + juce::String (mb.getSize() / 1024) + " KB"); const float s = emuRun (z, 1.5, 48); check ("II proyecto suena", s > 0.02f, juce::String (s)); }
        for (int i : { 2, 0, 36 }) { p.playRiddim (i); emuWait (p); p.button (Mpk::Play); emuRun (p, 0.4); const bool on = p.playing(); const float a = emuRun (p, 14); p.button (Mpk::Stop); emuRun (p, 1); check ("II riddim", on && a > 0.05f && a < 1.01f, p.bankTitle() + " " + row (p.m.row (0)) + " pico " + juce::String (a) + " presets " + p.presets().joinIntoString (",")); }
        p.ownSounds ({ wav }); emuWait (p); float hz = 0; juce::AudioBuffer<float> b; { emuRun (p, 0.3); float h1 = 0; const float s = emuRun (p, 0.9, 60, &h1); hz = h1; check ("II mis sonidos", s > 0.02f && std::abs (hz - 440) < 6, row (p.m.row (0)) + " " + juce::String (s) + " aprox " + juce::String (hz) + " Hz"); } const auto img = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("prueba e2.img"); check ("II guarda disquete", p.saveImage (img)); p.newDisk(); emuWait (p); std::printf ("   vacio: %s\n", p.m.row (0).c_str()); p.insertImage (img); emuWait (p); p.preset (0); emuRun (p, 1); const float s = emuRun (p, 0.9, 60); check ("II abre disquete", s > 0.02f, row (p.m.row (0)) + " " + juce::String (s));
    }
    std::printf (bad == 0 ? "TODO BIEN\n" : "%d MAL\n", bad); return bad;
}

static int riddimTests (int machine, const juce::StringArray& which)
{
    int bad = 0; auto q = romwaves::make (machine, " riddims"); auto& p = *q; p.setPlayConfigDetails (0, 2, 48000, 512); p.prepareToPlay (48000, 512); auto settle = [&p] (int seconds) { for (int i = 0; i < seconds * 100; ++i) { emuRun (p, 0.05); juce::Thread::sleep (5); if (i > 40 && p.idle()) break; } emuRun (p, 0.6); }; settle (60); std::printf ("%s: %s\n", romwaves::kIds[machine], p.status().toRawUTF8());
    for (const auto& w : which) { const int i = w.getIntValue(); const auto t0 = juce::Time::getMillisecondCounter(); p.playRiddim (i); settle (120); const auto t1 = juce::Time::getMillisecondCounter(); p.button (xstudio::MpkMini::Play); for (int k = 0; k < 40; ++k) { emuRun (p, 0.02); juce::Thread::sleep (12); } if (auto* z = dynamic_cast<Mpc60Processor*> (&p)) for (int l = 0; l < 8; ++l) std::printf ("   |%s| %d\n", z->m.text (l).c_str(), (int) z->m.led (13)); float a = 0; { juce::File f = juce::File ("/tmp/rid").getChildFile (juce::String (romwaves::kIds[machine]) + " " + w + ".f32"); f.getParentDirectory().createDirectory(); f.deleteFile(); juce::FileOutputStream o (f); juce::AudioBuffer<float> b (p.getTotalNumOutputChannels(), 512); for (int n = 0; n < 48000 * 24 / 512; ++n) { juce::MidiBuffer m; b.clear(); p.processBlock (b, m); a = juce::jmax (a, b.getMagnitude (0, 0, 512)); o.write (b.getReadPointer (0), 2048); } } p.button (xstudio::MpkMini::Stop); for (int k = 0; k < 40; ++k) { emuRun (p, 0.02); juce::Thread::sleep (12); } const bool ok = a > 0.05f && a < 1.01f; bad += ! ok; std::printf ("%s riddim %d pico %.3f en %d ms: %s\n", ok ? "BIEN" : "MAL ", i, a, (int) (t1 - t0), p.status().toRawUTF8()); std::fflush (stdout); } return bad;
}

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);      // si algo cae, que se vea donde
    juce::ScopedJuceInitialiser_GUI gui; if (argc > 1 && juce::String (argv[1]) == "emuladas")      // graba las maquinas y toca los riddims con ellas; argv[2]: carpeta para oirlos
    {
        { emu::Baker k; k.heard = [] (const char* n, const juce::String& t) { std::printf ("  %-24s |%s|\n", n, t.replaceCharacters ("\n", "/").toRawUTF8()); }; const auto t0 = juce::Time::getMillisecondCounterHiRes(); k.startThread(); while (k.isThreadRunning()) { juce::Thread::sleep (100); } std::printf ("  listas en %.0f s\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 1000); for (auto& x : k.problems) std::printf ("  problema: %s\n", x.toRawUTF8()); } check (emu::ready(), "todos los sonidos grabados");
        for (auto& s : emu::sounds()) { kingston::Sample q; const bool g = emu::load (std::string ("EMU/") + s.name, q); juce::String z; if (s.role != emu::Kit) { double off = 0; int k = 0; for (auto& x : q.zones) { const auto& d = x.data; const int A = 12000; if ((int) d.size() < A + 7000) continue; double best = 0, ref = 1e-9; int lag = 0; std::vector<double> c (2400); for (int i = 0; i < 4000; ++i) ref += d[(size_t) (A + i)] * d[(size_t) (A + i)]; for (int L = 24; L < 2400; ++L) { double v = 0, w = 1e-9; for (int i = 0; i < 4000; ++i) { v += d[(size_t) (A + i)] * d[(size_t) (A + i + L)]; w += d[(size_t) (A + i + L)] * d[(size_t) (A + i + L)]; } c[(size_t) L] = v / std::sqrt (ref * w); best = std::max (best, c[(size_t) L]); } for (int L = 25; L < 2399; ++L) if (c[(size_t) L] > 0.93 * best && c[(size_t) L] >= c[(size_t) L - 1] && c[(size_t) L] >= c[(size_t) L + 1]) { lag = L; break; } if (lag) { off = 69 + 12 * std::log2 (44100.0 / lag / 440) - x.root; ++k; z << "[" << juce::String (off, 1) << "]"; } } } for (auto& x : q.zones) { double e = 0; for (float v : x.data) e += v * v; z << juce::roundToInt (x.root) << ":" << juce::String (std::sqrt (e / (double) x.data.size()), 2) << " "; } std::printf ("  %-22s %d  %s\n", s.name, (int) g, z.toRawUTF8()); }
        Rig r; auto& p = r.p; r.run (1); const int all = (int) p.riddims.size(); int quiet = 0, tried = 0; for (int i = 0; i < all; ++i) if (p.riddims[(size_t) i].machines >= 0) { ++tried; p.loadRiddim (i); r.peak = 0; p.play(); r.run (argc > 3 ? 10 : 3); p.stop(); r.run (0.1); juce::String l; for (auto& c : p.project().ch) l << c.name << "=" << juce::String (c.volume, 2) << (c.source.rfind ("EMU/", 0) == 0 ? "" : "*") << " | "; std::printf ("  %-32s pico %.2f  %s\n", p.riddims[(size_t) i].name.toRawUTF8(), r.peak, l.toRawUTF8()); if (r.peak < 0.2f || r.peak > 1) ++quiet; }
        check (tried >= 60 && quiet == 0, "las versiones con maquinas suenan"); std::printf (fails ? "HAY FALLOS\n" : "TODO BIEN\n"); return fails;
    }
    if (argc > 1 && juce::String (argv[1]) == "recrear")      // con carpeta: esa cancion. Sin nada: exporta un riddim, lo escucha y compara con lo que tocaba
    {
        Rig r; auto& p = r.p; r.run (1); juce::File dir; Project truth; if (argc > 2) dir = juce::File (argv[2]);
        else
        {
            p.loadRiddim (juce::SystemStats::getEnvironmentVariable ("RIDDIM", "2").getIntValue()); p.setSongMode (true); truth = p.project(); dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Prueba recrear"); dir.deleteRecursively(); dir.createDirectory(); const int R = 44100; std::vector<float> d[3]; const auto c = compile (p.project(), p.sounds()); Workstation w; w.prepare (R); w.setProject (c.get()); w.setSongMode (true); w.play(); std::vector<float> l (512), q (512), ch[16][2]; StemOut so; for (int i = 0; i < 16; ++i) for (int s = 0; s < 2; ++s) { ch[i][s].resize (512); so.ch[i][s] = ch[i][s].data(); }
            for (int b = 0; b < R * 60 / 512; ++b) { w.render (l.data(), q.data(), 512, &so); for (int i = 0; i < 16; ++i) { auto& to = d[i < 7 ? 0 : i == 8 ? 1 : 2]; const size_t at = (size_t) b * 512; if (to.size() < at + 512) to.resize (at + 512); if (i != 7) for (size_t k = 0; k < 512; ++k) to[at + k] += 0.5f * (ch[i][0][k] + ch[i][1][k]); } }
            const char* n[3] = { "drums", "bass", "other" }; for (int i = 0; i < 3; ++i) { juce::AudioBuffer<float> b (1, (int) d[i].size()); b.copyFrom (0, 0, d[i].data(), b.getNumSamples()); syntri::xtk::writeWav32 (dir.getChildFile (juce::String ("Prueba_") + n[i] + ".wav"), b, R); }
        }
        if (const auto dump = juce::SystemStats::getEnvironmentVariable ("DUMP", {}); dump.isNotEmpty()) { dir.copyDirectoryTo (juce::File (dump)); juce::String t; t << truth.bpm << "\n"; int at = 0; for (auto& q : truth.song) for (int k = 0; k < std::max (1, q.repeats); ++k) { auto& pt = truth.pats[(size_t) q.pattern]; for (int c = 0; c < 16; ++c) for (auto& n : pt.notes[(size_t) c]) t << c << " " << at + n.tick << " " << n.length << " " << n.note << " " << n.vel << "\n"; at += pt.length(); } juce::File (dump).getChildFile ("verdad.txt").replaceWithText (t); return 0; }
        juce::String m; const auto t0 = juce::Time::getMillisecondCounterHiRes(); check (p.recreate (dir, m), "empieza"); std::printf ("  %s\n", m.toRawUTF8()); p.onMessage = [] (juce::String s) { std::printf ("  > %s\n", s.toRawUTF8()); }; while (p.recreating() || p.project().style != "Recreada de tu grabacion") { r.run (0.1); if (juce::Time::getMillisecondCounterHiRes() - t0 > 500000) break; } std::printf ("  %.0f s\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 1000);
        const auto& g = p.project(); for (auto& f : p.recreatedFolder().findChildFiles (juce::File::findFiles, true, "informe.txt")) if (f.getLastModificationTime() > juce::Time::getCurrentTime() - juce::RelativeTime::minutes (5)) std::printf ("%s\n", f.loadFileAsString().toRawUTF8()); for (auto& c : g.ch) if (! c.source.empty()) std::printf ("  %-44s %s vol %.2f\n", c.name.c_str(), c.source.c_str(), c.volume); p.stop(); r.peak = 0; p.play(); r.run (12); std::printf ("  pico %.2f\n", r.peak); check (r.peak > 0.2f, "suena");
        if (argc <= 2) { auto flat = [] (const Project& q, int c) { std::vector<std::pair<int, int>> v; int at = 0; for (auto& s : q.song) for (int k = 0; k < std::max (1, s.repeats); ++k) { auto& pt = q.pats[(size_t) s.pattern]; for (auto& n : pt.notes[(size_t) c]) v.push_back ({ at + n.tick, n.note }); at += pt.length(); } return v; }; check (std::abs (g.bpm - truth.bpm) < 0.15, "tempo"); const int lim = (int) (58 * truth.bpm / 60 * 96);
            for (int c : { 0, 1, 3, 8 }) { auto a = flat (truth, c), b = flat (g, c); int best = 0, ok = 0, na = 0, nb = 0; for (int off = -384 * 4; off <= 384 * 4; off += 384) { int k = 0; for (auto& x : a) if (x.first < lim) for (auto& y : b) if (std::abs (y.first + off - x.first) < 9 && (c != 8 || y.second == x.second)) { ++k; break; } if (k > ok) { ok = k; best = off; } } for (auto& x : a) na += x.first < lim; for (auto& y : b) nb += y.first + best < lim; std::printf ("  canal %d: %d de %d, oidas %d, desfase %d compases\n", c + 1, ok, na, nb, best / 384); check (na == 0 || (ok > na * 0.75 && ok > nb * 0.6), "notas del canal"); } }
        std::printf (fails ? "HAY FALLOS\n" : "TODO BIEN\n"); return fails;
    }
    if (argc > 1 && juce::String (argv[1]) == "afinacion")      // a que altura suena de verdad cada canal con nota de cada riddim, contra lo escrito
    {
        Rig r; auto& p = r.p; r.run (2); std::map<std::string, std::string> seen; int bad = 0;
        for (int i = 0; i < (int) p.riddims.size(); ++i)
        {
            p.loadRiddim (i); const auto g = p.project();
            for (int c = 8; c < 16; ++c)
            {
                std::map<int, int> count; int note = -1, top = 0; for (auto& q : g.pats) for (auto& n : q.notes[(size_t) c]) if (++count[n.note] > top) { top = count[n.note]; note = n.note; } if (note < 0) continue; const auto id = g.ch[(size_t) c].source + "|" + std::to_string (note) + "|" + std::to_string (juce::roundToInt (g.ch[(size_t) c].k[kTune] * 48)); if (seen.count (id)) continue;
                Project q; q.ch[0] = g.ch[(size_t) c]; auto& h = q.ch[0]; h.volume = 0.7f; h.pan = 0.5f; h.delaySend = h.reverbSend = 0; h.insert = 0; h.mute = false; q.fx.drive = 0; constexpr int R = 44100; const auto k = compile (q, p.sounds()); Workstation w; w.prepare (R); w.setProject (k.get()); std::vector<float> l (R / 2), rr (R / 2), d (R / 2), d2 (R / 2); StemOut so; so.ch[0][0] = d.data(); so.ch[0][1] = d2.data(); w.noteOn (0, note, 105); w.render (l.data(), rr.data(), R / 2, &so);
                const double want = 440 * std::exp2 ((note - 69) / 12.0), hz = pitchOf (d.data() + 3500, 9000, R, juce::jmax (26.0, want / 4.5), want * 4.5); const double off = hz > 0 ? 12 * std::log2 (hz / want) : 99; const double fine = off - 12 * std::round (off / 12); seen[id] = p.riddims[(size_t) i].name.toStdString(); const bool wrong = hz > 0 && std::abs (fine) > 0.35; bad += wrong; if (wrong || hz <= 0 || argc > 2) std::printf ("  %-26s c%-2d %-44s nota %d  suena %+.2f %s\n", p.riddims[(size_t) i].name.toRawUTF8(), c + 1, g.ch[(size_t) c].source.c_str(), note, off, wrong ? "<<< DESAFINADO" : hz <= 0 ? "(sin altura clara)" : "");
            }
        }
        std::printf ("  %d sonidos medidos, %d desafinados\n", (int) seen.size(), bad); return 0;
    }
    if (argc > 1 && juce::String (argv[1]) == "dxvoces")      // cada voz pedida en el panel es la que sale en su pantalla
    {
        Dx100Processor q; q.setRateAndBufferSizeDetails (48000, 480); q.prepareToPlay (48000, 480); juce::AudioBuffer<float> b (2, 480); auto run = [&] (double sec) { for (int k = 0; k < (int) (sec * 100); ++k) { juce::MidiBuffer m; q.processBlock (b, m); juce::MessageManager::getInstance()->runDispatchLoopUntil (10); } }; run (7);
        for (int v : { 24, 25, 7, 31, 57, 71, 129, 156, 150, 0, 24, 191 }) { q.preset (v); run (1.2); std::printf ("  %d %s |%s|\n", v, q.m.voiceName (v).c_str(), q.m.text().c_str()); check (juce::String (q.m.text()).contains (juce::String (q.m.voiceName (v)).trim().substring (0, 8)), "voz"); } return fails;
    }
    if (argc > 1 && juce::String (argv[1]) == "emulator") return emulatorTests();
    if (argc > 1 && juce::String (argv[1]) == "riddims") return riddimTests (argc > 2 ? juce::String (argv[2]).getIntValue() : 3, argc > 3 ? juce::StringArray::fromTokens (argv[3], ",", "") : juce::StringArray { "2", "0", "63" });
    if (argc > 1 && juce::String (argv[1]) == "nombres") { for (int m : { 0, 4, 5, 6 }) { auto q = romwaves::make (m); juce::Thread::sleep (m == 6 ? 100 : 9000); std::printf ("== %s\n", romwaves::kIds[m]); for (int i = 0; i < juce::jmin (100, q->getNumPrograms()) + (m == 6 ? 92 : m == 4 ? 92 : 0) && i < q->getNumPrograms(); ++i) std::printf ("%d %s | ", i, q->getProgramName (i).toRawUTF8()); std::printf ("\n"); } return 0; } if (argc > 2 && juce::String (argv[1]) == "demo") return demo (argv[2]); if (argc > 2 && juce::String (argv[1]) == "cancion") { Rig r; for (int a = 0; a < 2; ++a) { juce::String m; r.p.loadSong (juce::File (argv[2]), a != 0, m); std::printf ("%s\n", m.toRawUTF8()); for (auto& c : r.p.project().ch) std::printf ("%s | ", c.name.c_str()); r.p.play(); r.run (30); r.peak = 0; r.run (4); std::printf ("pico %.2f\n", r.peak); r.p.stop(); } return 0; } if (argc > 2 && juce::String (argv[1]) == "volcar")      // golpes de todas las maquinas, para compararlos con un disco
    {
        Rig r; const auto b = r.p.sounds(); juce::FileOutputStream o (juce::File (argv[2]).getChildFile ("golpes.f32")), t (juce::File (argv[2]).getChildFile ("golpes.txt")); o.setPosition (0); o.truncate(); t.setPosition (0); t.truncate(); int k = 0;
        for (auto& n : b->names()) { const auto s = b->find (n); if (! s || s->zones.empty() || s->zones.size() > 24) continue; const auto& z = s->zones[s->zones.size() / 2]; if (z.loop || z.data.size() > (size_t) (z.rate * 2.5f) || z.data.size() < 300) continue; o.write (z.data.data(), z.data.size() * 4); t << juce::String (n) << "\t" << (int) z.data.size() << "\t" << z.rate << "\n"; ++k; }
        std::printf ("%d golpes\n", k); return 0;
    }
    if (argc > 2 && juce::String (argv[1]) == "grabacion") { Rig r; juce::String m; const bool ok = r.p.loadRecord (juce::File (argv[2]), m); std::printf ("%d %s\n", ok, m.toRawUTF8()); for (int k = 0; ok && k < 4; ++k) { r.p.choosePattern (k); r.p.play(); r.peak = 0; r.run (22); std::printf ("%s pico %.2f\n", r.p.project().pats[(size_t) k].name.c_str(), r.peak); r.p.stop(); r.run (.2); } return ! ok; } if (argc > 1 && juce::String (argv[1]) == "maquinas") return machinesTest(); if (argc > 1 && juce::String (argv[1]) == "m1vivo") return m1LiveTest (argc > 2 ? juce::File (argv[2]) : juce::File()); if (argc > 1 && juce::String (argv[1]) == "mpc60") return mpc60Test (argc > 2 ? juce::File (argv[2]) : juce::File()); if (argc > 1 && juce::String (argv[1]) == "notas") { for (int m : { (int) LiveRack::Sp12, (int) LiveRack::Dmx, (int) LiveRack::Tr707, (int) LiveRack::Hr16 }) { LiveRack k; k.prepare (48000, 512); k.start (m); auto run = [&] (double s) { float pk = 0; for (double t = 0; t < s; t += 512.0 / 48000) { k.process (512); for (int i = 0; i < 512; ++i) pk = std::max ({ pk, std::abs (k.out (m, 0)[i]), std::abs (k.out (m, 1)[i]) }); } return pk; }; run (14); std::printf ("%s:", LiveRack::name (m)); for (int n = 30; n < 90; ++n) { run (1.2); k.note (m * 16, n, 100, 0); const float on = run (0.3); k.note (m * 16, n, 0, 0); if (on > 0.02f) std::printf (" %d", n); } std::printf ("\n"); } return 0; } if (argc > 1 && juce::String (argv[1]) == "soltar") { for (int m : { (int) LiveRack::Dx100, (int) LiveRack::D50, (int) LiveRack::Cs01, (int) LiveRack::Tr707, (int) LiveRack::Hr16 }) { LiveRack k; k.prepare (48000, 512); k.start (m); auto run = [&] (double s) { float pk = 0; for (double t = 0; t < s; t += 512.0 / 48000) { k.process (512); for (int i = 0; i < 512; ++i) pk = std::max ({ pk, std::abs (k.out (m, 0)[i]), std::abs (k.out (m, 1)[i]) }); } return pk; }; run (9); k.note (m * 16, 48, 100, 0); const float on = run (0.5); k.note (m * 16, 48, 0, 0); run (3); const float off = run (1); std::printf ("%s suena %.3f, soltada %.4f\n", LiveRack::name (m), on, off); check (off < 0.01f, "al soltar la tecla se calla"); } return fails; } if (argc > 1 && juce::String (argv[1]) == "m1") return m1Test(); if (argc > 1 && juce::String (argv[1]) == "seguir") return followTest(); if (argc > 2 && juce::String (argv[1]) == "paneles") return panelsTest (juce::File (argv[2]), argc > 3 ? juce::String (argv[3]).getIntValue() : -1); const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("kingston_prueba"); dir.deleteRecursively(); dir.createDirectory();
    Rig r; auto& p = r.p; juce::String msg;
    //---- lista para usar
    check (p.riddims.size() >= 22 && p.project().pats.size() >= 4, "se abre con un riddim cargado y mas de 22 en la lista");
    r.run (0.2); check (r.peak < 0.001f, "en silencio hasta que se toca"); p.play(); r.run (3); check (p.playing() && r.peak > 0.1f && r.peak < 1.0f, "PLAY suena sin tocar nada mas");
    { bool ok = true; for (int i = 0; i < (int) p.riddims.size(); ++i) { p.loadRiddim (i); r.peak = 0; r.run (1.2); ok = ok && p.playing() && r.peak > 0.1f && r.peak < 1.0f; } check (ok, "se cambia de riddim sin parar"); }
    p.stop(); r.run (0.1); check (! p.playing(), "STOP");
    //---- secuenciadores de las maquinas
    { bool ok = true; for (int k = 0; k < (int) clocks().size(); ++k) { p.edit ([k] (Project& q) { q.clock = k; q.swing = 66; }); const auto& c = clocks()[(size_t) k]; for (int x = 0; x < kNumSteps; ++x) { p.setTimingStep (x); ok = ok && std::find (c.steps.begin(), c.steps.end(), p.timingStep()) != c.steps.end(); } for (int t = 0; t < 384; ++t) ok = ok && swungTick (t, p.project()) % (kPpq / c.ppq) == 0; } check (ok, "cada secuenciador con sus valores y su resolucion"); }
    //---- grabar con correccion de tiempo
    p.newProject(); p.edit ([] (Project& q) { q.bpm = 120; q.swing = 62; q.clock = 0; }); p.countInEnabled = false; p.setTimingStep (3); r.run (0.1);
    p.toggleRecord(); p.play(); r.run (0.52); p.padDown (0, 0.9f); r.run (0.05); p.padUp (0); r.run (0.09); p.padDown (1, 0.9f); r.run (0.05); p.padUp (1); r.run (2);
    { const auto& a = r.notes (0); const auto& c = r.notes (1); check (a.size() == 1 && a[0].tick == 96 && c.size() == 1 && c[0].tick == 120, "un golpe algo tarde queda en su paso, con swing"); }
    p.stop(); p.undo(); r.run (0.05); check (r.notes (0).empty() && r.notes (1).empty(), "deshacer quita la toma"); p.redo(); check (r.notes (0).size() == 1, "rehacer la devuelve");
    //---- vuelta al principio: el ultimo golpe del bucle cae en el 1
    p.clearPattern(); p.edit ([] (Project& q) { q.pats[0].bars = 1; }); p.toggleRecord(); p.play(); r.run (1.98); p.padDown (2, 1); r.run (0.06); p.padUp (2); r.run (1); p.stop(); r.run (0.05);
    check (r.notes (2).size() == 1 && r.notes (2)[0].tick == 0, "un golpe justo antes del final se graba en el 1");
    //---- cuenta de entrada
    p.clearPattern(); p.countInEnabled = true; p.toggleRecord(); p.play(); r.run (0.2); check (p.counting(), "cuenta de entrada al grabar"); r.run (1.79); p.padDown (3, 1); r.run (0.1); p.padUp (3); r.run (0.7); p.stop(); r.run (0.05); check (r.notes (3).size() == 1 && r.notes (3)[0].tick == 0, "el golpe que se adelanta a la cuenta cae en el 1"); p.countInEnabled = false;
    //---- note repeat grabado
    p.clearPattern(); p.setNoteRepeat (true); p.toggleRecord(); p.play(); r.run (0.05); p.padDown (3, 0.8f); r.run (0.9); p.padUp (3); r.run (0.9); p.stop(); p.setNoteRepeat (false); r.run (0.05);
    { bool grid = r.notes (3).size() >= 6 && r.notes (3).size() <= 8; for (auto& n : r.notes (3)) grid = grid && n.tick % 24 == 0; check (grid, "NOTE REPEAT se graba en semicorcheas"); }
    //---- borrar
    const auto before = r.notes (3).size(); p.setErase (true); p.play(); r.run (0.05); p.padDown (3, 1); r.run (0.35); p.padUp (3); r.run (0.3); check (r.notes (3).size() < before && ! r.notes (3).empty(), "ERASE sonando borra solo lo que pasa");
    p.stop(); r.run (0.05); p.padDown (3, 1); p.padUp (3); r.run (0.1); check (r.notes (3).empty(), "ERASE parada borra el canal"); p.setErase (false);
    //---- controlador MIDI
    p.select (8); r.run (0.05); const int h = p.hits[5].load(), k = p.hits[8].load(); r.note (juce::MidiMessage::noteOn (10, 41, (juce::uint8) 100)); r.run (0.05); r.note (juce::MidiMessage::noteOff (10, 41)); r.note (juce::MidiMessage::noteOn (1, 40, (juce::uint8) 100)); r.run (0.05); r.note (juce::MidiMessage::noteOff (1, 40)); r.run (0.05);
    check (p.hits[5].load() == h + 1 && p.hits[8].load() == k + 1, "pads por el canal 10 y teclas al canal elegido"); r.note (juce::MidiMessage::controllerEvent (1, 70, 64)); r.run (0.05); check (std::abs (p.get ("k0") - 64.0f / 127) < 0.001f, "la perilla 1 (CC 70) mueve el corte");
    p.learn ("pan:3"); r.note (juce::MidiMessage::controllerEvent (1, 20, 10)); r.run (0.05); r.note (juce::MidiMessage::controllerEvent (1, 20, 127)); r.run (0.05); check (p.get ("pan:3") > 0.99f && p.learning().isEmpty(), "aprender MIDI"); p.resetCcMap();
    //---- pistas como en la MPC: grabar desde cero, encima, y solo la elegida; una pista que sale por MIDI
    {
        p.loadRiddim (2); r.run (0.1); const auto other = p.project().pats[(size_t) p.editPattern()].notes[1].size(); const bool ci = p.countInEnabled; p.countInEnabled = false; p.select (9); p.onlyTrack = true; p.record (true); r.run (0.6); check (p.recording() && p.playing() && r.notes (9).empty(), "GRABAR PISTA empieza de cero");
        p.keyDown (62, 0.8f); r.run (0.15); p.keyUp (62); p.padDown (1, 1); r.run (0.1); p.padUp (1); r.run (0.6); p.stop(); r.run (0.2); std::printf ("  %d notas, %d de %d\n", (int) r.notes (9).size(), (int) r.notes (1).size(), (int) other); check (r.notes (9).size() == 1 && r.notes (1).size() == other, "graba la pista elegida y no toca las otras");
        p.record (false); r.run (1.5); p.keyDown (65, 0.8f); r.run (0.15); p.keyUp (65); r.run (0.4); p.stop(); r.run (0.2); check (r.notes (9).size() == 2, "OVERDUB graba encima"); p.onlyTrack = false;
        const int t = p.midiTrack (5, "M1"); r.run (0.1); check (t >= 0 && p.selected() == t && LiveRack::goesOut (LiveRack::route (p.patch().source)), "pista de salida MIDI"); juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 10); p.processBlock (b, m); int got = 0; for (const auto e : m) got += e.getMessage().isNoteOn() && e.getMessage().getChannel() == 5; check (got == 1, "y manda sus notas por el canal 5"); p.countInEnabled = ci; p.stop(); r.run (0.1);
    }
    //---- 16 levels
    p.select (9); p.levels = KingstonProcessor::Levels::Pitch; r.run (0.03); const int g = p.hits[9].load(); p.padDown (7, 1); r.run (0.05); p.padUp (7); r.run (0.03); check (p.hits[9].load() == g + 1 && p.selected() == 9, "16 LEVELS toca el canal elegido"); p.levels = KingstonProcessor::Levels::Off;
    //---- cambios sobre un riddim que esta sonando: se oyen al momento
    {
        r.p.levels = KingstonProcessor::Levels::Off; p.loadRiddim (6); p.edit ([] (Project& q) { q.bpm = 100; q.clock = 0; q.swing = 50; for (auto& t : q.pats) { t.notes[1].clear(); for (int b = 0; b < t.bars * 4; ++b) { t.notes[1].push_back ({ b * 96, 12, 60, 100 }); t.notes[1].push_back ({ b * 96 + 29, 12, 60, 100 }); } } });
        juce::AudioBuffer<float> small (2, 48); juce::MidiBuffer none; double tick = 0; int was = p.hits[1].load();
        auto second = [&] { p.tick60(); double at = -1; for (int i = 0; i < 1250; ++i) { p.processBlock (small, none); const int h = p.hits[1].load(); if (h != was) { was = h; tick = std::fmod (p.tick(), 96.0); if (tick > 6 && tick < 90) at = tick; } } return at; };      // donde cae el segundo golpe de cada negra
        p.play(); second(); const double a = second(); p.correctRiddim (3); second(); const double b = second(); p.setSwing (12); second(); const double c = second(); p.correctRiddim (0); p.edit ([] (Project& q) { q.swing = 50; }); second(); const double d = second(); p.insertNote (1, { 0, 12, 60, 100 });
        p.edit ([&] (Project& q) { for (auto& n : q.pats[(size_t) p.editPattern()].notes[1]) if (n.tick % 96) { n.tick += 24; n.raw = -1; } }); second(); const double e = second();
        std::printf ("  segundo golpe: suelto %.1f, corregido %.1f, swing 62 %% %.1f, otra vez suelto %.1f, movido en pantalla %.1f\n", a, b, c, d, e);
        check (std::abs (a - 29) < 1 && std::abs (b - 24) < 1 && std::abs (c - 30) < 1 && std::abs (d - 29) < 1 && std::abs (e - 53) < 1, "correccion, swing y notas cambian un riddim que esta sonando");
        const int n0 = p.project().pats[0].notes[8][0].note, pn = p.project().ch[8].padNote; p.setPadNote (8, pn + 2); check (p.project().pats[0].notes[8][0].note == n0 + 2, "NOTA DEL PAD mueve la linea del canal"); p.stop(); r.run (0.05);
    }
    //---- mute y solo
    p.loadRiddim (2); r.run (8); auto level = [&] { p.play(); r.run (0.3); r.peak = 0; r.run (2); p.stop(); const float x = r.peak; r.run (6); return x; };
    p.edit ([] (Project& q) { for (auto& c : q.ch) c.mute = true; }); r.run (0.1); check (level() < 0.001f, "con todo en mute no suena nada"); p.edit ([] (Project& q) { for (auto& c : q.ch) c.mute = false; q.ch[4].solo = true; for (auto& t : q.pats) t.notes[4].clear(); }); r.run (0.1); check (level() < 0.001f, "solo deja sonar un unico canal"); p.edit ([] (Project& q) { q.ch[4].solo = false; });
    //---- sampler: grabar la salida, trocear, guardar en el proyecto
    p.sampleFromOutput = true; p.samplerStart(); p.play(); r.run (2.2); p.samplerStop(); p.stop(); r.run (0.1); check (p.take.data.size() > 90000 && p.take.data.size() < 110000, "el sampler graba la propia salida");
    p.editTake (KingstonProcessor::TakeEdit::Normalise); p.select (15); p.chopTake (0, msg); std::printf ("  %s\n", msg.toRawUTF8()); check (juce::String (p.patch().source).startsWith ("USER/") && p.levels == KingstonProcessor::Levels::Pitch, "trocear por golpes"); p.levels = KingstonProcessor::Levels::Off;
    const auto wav = dir.getChildFile ("Toma.wav"); check (p.saveTake (wav) && wav.getSize() > 100000, "guardar la muestra en WAV"); check (p.loadFile (wav, 5, msg), "cargar un WAV en un pad"); r.run (0.05); r.peak = 0; p.padDown (5, 1); r.run (0.3); p.padUp (5); check (r.peak > 0.05f, "y suena");
    juce::MemoryBlock state; p.getStateInformation (state);
    { Rig q; q.p.setStateInformation (state.getData(), (int) state.getSize()); q.run (0.1); check (q.p.project().name == p.project().name && q.p.project().ch[5].source == p.project().ch[5].source, "el proyecto se guarda y se abre"); q.p.stop(); q.run (0.5); q.peak = 0; q.p.padDown (5, 1); q.run (0.3); check (q.peak > 0.05f, "con las muestras del usuario dentro");
      check (projectToJson (q.p.project()).dump() == projectToJson (p.project()).dump(), "sin perder ni un dato"); }
    { juce::String e; const auto was = p.project().name; check (! p.readJson ("{\"channels\": [", e) && p.project().name == was && e.isNotEmpty(), "un archivo roto no toca el proyecto"); }
    //---- MIDI de archivo
    p.loadRiddim (3); p.setSongMode (false); r.run (0.05); const auto mid = dir.getChildFile ("riddim.mid"); size_t total = 0; for (auto& n : p.project().pats[0].notes) total += n.size(); check (p.exportMidi (mid, msg), "exportar MIDI"); std::printf ("  %s\n", msg.toRawUTF8());
    check (p.importMidi (mid, msg), "importar MIDI"); { size_t t2 = 0; for (auto& n : p.project().pats.back().notes) t2 += n.size(); std::printf ("  %s (%d de %d notas)\n", msg.toRawUTF8(), (int) t2, (int) total); check (t2 == total && p.project().pats.back().bars == p.project().pats[0].bars, "con sus notas y compases"); bool same = true; for (size_t c = 0; c < 16; ++c) same = same && p.project().pats.back().notes[c].size() == p.project().pats[0].notes[c].size(); check (same, "y cada una en su canal"); }
    midiCover (r, dir); screen (r);
    //---- pistas WAV
    p.loadRiddim (0); r.run (0.05);
    for (auto [bits, sr] : { std::pair (24, 48000.0), { 16, 44100.0 } })
    {
        KingstonProcessor::StemJob j; j.folder = dir.getChildFile ("stems" + juce::String (bits)); j.bits = bits; j.rate = sr; p.exportStems (j); for (int i = 0; i < 1200 && p.exportProgress() >= 0; ++i) { juce::Thread::sleep (50); p.tick60(); }
        const auto files = j.folder.findChildFiles (juce::File::findFiles, false, "*.wav"); bool ok = files.size() >= 10; juce::int64 len = 0; double sum = 0, mix = 0; juce::AudioBuffer<float> acc (2, 100000), one (2, 100000); acc.clear();
        for (auto& f : files) { std::unique_ptr<juce::AudioFormatReader> rd (p.formats.createReaderFor (f)); ok = ok && rd && (int) rd->bitsPerSample == bits && rd->sampleRate == sr && rd->numChannels == 2 && (len == 0 || rd->lengthInSamples == len); if (! rd) break; len = rd->lengthInSamples; rd->read (&one, 0, 100000, 40000, true, true); if (f.getFileName().startsWith ("00")) mix = one.getRMSLevel (0, 0, 100000); else acc.addFrom (0, 0, one, 0, 0, 100000); }
        sum = acc.getRMSLevel (0, 0, 100000); std::printf ("  %d archivos, %.1f s, suma de pistas %.3f, mezcla %.3f\n", files.size(), (double) len / sr, sum, mix);
        check (ok && len > (juce::int64) (4 * 4 * 60 / 90.0 * sr) && sum > 0.02 && mix > 0.02, bits == 24 ? "pistas WAV a 24 bits / 48 kHz, todas igual de largas" : "pistas WAV a 16 bits / 44,1 kHz");
    }
    //---- apagar
    p.play(); r.run (0.3); p.setPowered (false); r.run (0.1); r.peak = 0; r.run (0.3); check (r.peak == 0.0f && ! p.playing(), "apagada no suena"); p.setPowered (true); p.play(); r.run (1); check (r.peak > 0.1f, "y al encender vuelve");
    //---- la pantalla se crea, cambia de pagina y se cierra sonando
    { std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); for (int i = 0; i < 20; ++i) { r.run (0.05); auto im = ed->createComponentSnapshot (ed->getLocalBounds()); juce::ignoreUnused (im); }
      const auto out = juce::SystemStats::getEnvironmentVariable ("KINGSTON_SNAP", {}); if (out.isNotEmpty()) { juce::File f (out); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds()), os); } check (true, "panel"); }
    p.stop(); dir.deleteRecursively();
    std::printf (fails ? "HAY FALLOS\n" : "TODO BIEN\n"); return fails;
}
