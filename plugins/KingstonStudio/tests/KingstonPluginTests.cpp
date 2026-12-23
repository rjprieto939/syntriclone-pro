// Pruebas del procesador completo de la Kingston, como lo usa una persona: tocar, grabar, borrar, samplear, exportar
#include "plugin/KingstonProcessor.h"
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

int main()
{
    juce::ScopedJuceInitialiser_GUI gui; const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("kingston_prueba"); dir.deleteRecursively(); dir.createDirectory();
    Rig r; auto& p = r.p; juce::String msg;
    //---- lista para usar
    check (p.riddims.size() >= 22 && p.project().pats.size() >= 4, "se abre con un riddim cargado y mas de 22 en la lista");
    r.run (0.2); check (r.peak < 0.001f, "en silencio hasta que se toca"); p.play(); r.run (3); check (p.playing() && r.peak > 0.1f && r.peak < 1.0f, "PLAY suena sin tocar nada mas");
    { bool ok = true; for (int i = 0; i < (int) p.riddims.size(); ++i) { p.loadRiddim (i); r.peak = 0; r.run (1.2); ok = ok && p.playing() && r.peak > 0.1f && r.peak < 1.0f; } check (ok, "se cambia de riddim sin parar"); }
    p.stop(); r.run (0.1); check (! p.playing(), "STOP");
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
    //---- 16 levels
    p.select (9); p.levels = KingstonProcessor::Levels::Pitch; r.run (0.03); const int g = p.hits[9].load(); p.padDown (7, 1); r.run (0.05); p.padUp (7); r.run (0.03); check (p.hits[9].load() == g + 1 && p.selected() == 9, "16 LEVELS toca el canal elegido"); p.levels = KingstonProcessor::Levels::Off;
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
    check (p.importMidi (mid, msg), "importar MIDI"); { size_t t2 = 0; for (auto& n : p.project().pats.back().notes) t2 += n.size(); std::printf ("  %s (%d de %d notas)\n", msg.toRawUTF8(), (int) t2, (int) total); check (t2 == total && p.project().pats.back().bars == 4, "con sus notas y compases"); }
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
