#include <set>
// Pruebas del secuenciador: reloj de 96 PPQ, Timing Correct, swing, note repeat, grabacion y motores.
#include <JuceHeader.h>
#include "seq/Sequencer.h"
#include "seq/MusicTools.h"
#include "seq/Chords.h"
#include "seq/NativeSynths.h"
#include "seq/Chop.h"
#include "seq/BeatProject.h"
#include "seq/Synth.h"
#include "seq/SongTools.h"
#include "seq/NativeSynths2.h"
#include "seq/Groove.h"
#include "seq/SampleChannel.h"
#include "seq/Fills.h"
#include "seq/SongStructures.h"
#include "seq/FM6Synth.h"
#include "seq/OB8Synth.h"
#include "seq/SFXSynth.h"
#include "seq/LatinKits.h"
#include "seq/LatinWavetable.h"
#include "seq/ThunderDrum.h"
#include "seq/LoopResynth.h"
#include "seq/KitImport.h"
#include "seq/LoopCloner.h"
#include "seq/GenreStyles.h"
#include "seq/AcousticSynths.h"
#include "core/PitchDetect.h"
#include "seq/MixAssistant.h"
#include "seq/DawExport.h"
#include "seq/AcousticKits.h"
#include "seq/PolyMemorySynth.h"
#include "fx/rtconsole/RtConsole.h"

using namespace juce;
using namespace syntri::seq;

namespace
{
    int failures = 0;
    void check (bool ok, const String& what)
    {
        std::cout << (ok ? "[ OK ] " : "[FAIL] ") << what << std::endl;
        if (! ok) ++failures;
    }

    /** Instrumento de prueba: registra la muestra exacta de cada nota. */
    struct Probe : public Instrument
    {
        int64 elapsed = 0;
        std::vector<std::pair<int64, int>> onsets;
        String getTypeName() const override { return "probe"; }
        void prepare (double, int) override {}
        void noteOn (int note, int, int) override { onsets.push_back ({ elapsed, note }); }
        void noteOff (int) override {}
        void allNotesOff() override {}
        void render (AudioBuffer<float>&, int, int n) override { elapsed += n; }
    };
}

static PlaylistClip mkClip (int sequence, int track, int startBar, int lenBars, int id)
{
    PlaylistClip c;
    c.sequence = sequence; c.track = track; c.start = startBar * ticksPerBar4_4; c.length = lenBars * ticksPerBar4_4; c.id = id;
    return c;
}

int main()
{
    const double sr = 44100.0;

    // ---- Swing (Roger Linn): la primera 1/16 del par dura swing% de una corchea (48 ticks)
    {
        TimingCorrect tc;
        tc.division = Division::q16;
        const int expected[][2] = { { 50, 0 }, { 54, 2 }, { 58, 4 }, { 62, 6 }, { 66, 8 }, { 71, 10 }, { 75, 12 } };
        bool ok = true;
        String got;
        for (auto& e : expected) { tc.swing = e[0]; ok = ok && tc.swingOffsetTicks() == e[1]; got << e[0] << "%=" << tc.swingOffsetTicks() << " "; }
        check (ok, "Swing 1/16 en ticks: " + got);
        tc.division = Division::q8;
        tc.swing = 66;
        check (tc.swingOffsetTicks() == 15, "Swing 1/8 al 66 % = 15 ticks (" + String (tc.swingOffsetTicks()) + ")");
        tc.division = Division::q16t;
        check (tc.swingOffsetTicks() == 0, "Sin swing en tresillos (como la MPC)");
    }

    // ---- Timing Correct
    {
        TimingCorrect tc;
        tc.division = Division::q16;
        check (tc.apply (13) == 24 && tc.apply (11) == 0 && tc.apply (370) == 360, "Cuantizacion 1/16 a la rejilla mas cercana");
        tc.swing = 66;
        check (tc.apply (30) == 32 && tc.apply (50) == 48, "Cuantizacion 1/16 con swing 66 % (nota par +8)");
        tc.swing = 50;
        tc.division = Division::q16t;
        check (tc.apply (10) == 16 && tc.apply (7) == 0, "Cuantizacion 1/16(3) = 16 ticks");
        tc.division = Division::q8t;
        check (tc.apply (20) == 32, "Cuantizacion 1/8(3) = 32 ticks");
        tc.division = Division::q32t;
        check (tc.apply (5) == 8, "Cuantizacion 1/32(3) = 8 ticks");
        tc.division = Division::q16;
        tc.strength = 50;
        check (tc.apply (10) == 5, "Fuerza 50 % mueve la nota la mitad");
        tc.strength = 100;
        tc.shiftTicks = 3;
        check (tc.apply (25) == 27, "Desplazamiento +3 ticks");
        check (divisionTicks (Division::q32) == 12 && divisionTicks (Division::q64) == 6 && divisionTicks (Division::q4) == 96, "Divisiones a 96 PPQ");
        check (formatBBT (0) == "001:01:00" && formatBBT (384 + 96 + 5) == "002:02:05", "Pantalla BAR:BEAT:TICK");
    }

    // ---- Reloj exacto a la muestra
    {
        Clock c;
        c.setSampleRate (sr);
        c.setTempo (90.0);
        check (std::abs (c.samplesPerTick() - 306.25) < 1e-12, "90 BPM a 44,1 kHz = 306,25 muestras por tick");
        check (c.sampleOfTick (384000) == 117600000, "Tick 384000 (1000 compases) cae en la muestra exacta (sin deriva)");
    }

    // ---- Reproduccion: cada nota en su muestra exacta, bloques irregulares, 20 vueltas de bucle
    {
        SequencerEngine eng;
        eng.prepare (sr, 512);
        auto probe = std::make_unique<Probe>();
        auto* pr = probe.get();
        const int ch = eng.addInstrument (std::move (probe));
        auto& s = eng.currentSequence();
        s.bars = 2;
        s.bpm = 93.0;
        eng.ensureTracks(); // pista i = canal i
        for (int i = 0; i < 32; ++i)
        {
            Note n; n.tick = i * 24 + ((i & 1) ? 8 : 0); n.note = 60; n.id = eng.nextNoteId();
            s.tracks[(size_t) ch].notes.push_back (n);
        }
        eng.setTempo (93.0);
        eng.commit();
        eng.start (0, false);
        AudioBuffer<float> buf (2, 4096);
        Random r (7);
        const double spt = sr * 60.0 / (93.0 * 96.0);
        int64 total = 0;
        while (total < (int64) (spt * 768 * 20))
        {
            const int n = 64 + r.nextInt (900);
            eng.renderBlock (buf, n, total);
            total += n;
        }
        bool exact = ! pr->onsets.empty();
        int64 worst = 0;
        size_t i = 0;
        for (auto& [smp, note] : pr->onsets)
        {
            const int64 loop = (int64) (i / 32), k = (int64) (i % 32);
            const int64 tick = loop * 768 + k * 24 + ((k & 1) ? 8 : 0);
            const int64 expected = (int64) std::floor (tick * spt + 0.5);
            worst = std::max (worst, std::abs (smp - expected));
            exact = exact && smp == expected;
            ++i;
        }
        check (exact && pr->onsets.size() >= 32 * 19, "Reproduccion exacta a la muestra en " + String ((int) pr->onsets.size()) + " notas (error max " + String (worst) + " muestras)");
        eng.stop();
    }

    // ---- Note Repeat 1/16 con swing 58 %: golpes en la rejilla exacta mientras se mantiene el pad
    {
        SequencerEngine eng;
        eng.prepare (sr, 512);
        auto probe = std::make_unique<Probe>();
        auto* pr = probe.get();
        eng.padChannel = eng.addInstrument (std::move (probe));
        eng.setTempo (120.0);
        eng.timingCorrect.division = Division::q16;
        eng.timingCorrect.swing = 58;
        eng.repeatFollowsTC = true;
        eng.noteRepeat = true;
        eng.countInBars = 0;
        eng.start (0, false);
        AudioBuffer<float> buf (2, 512);
        eng.padInput (0, 110);
        const double spt = sr * 60.0 / (120.0 * 96.0);
        for (int b = 0; b < (int) (spt * 384 / 256); ++b)
            eng.renderBlock (buf, 256, 0);
        bool ok = pr->onsets.size() >= 15;
        for (size_t k = 0; k < pr->onsets.size() && k < 16; ++k)
        {
            const int64 tick = (int64) k * 24 + ((k & 1) ? 4 : 0);
            ok = ok && pr->onsets[k].first == (int64) std::floor (tick * spt + 0.5);
        }
        check (ok, "Note Repeat 1/16 swing 58 %: " + String ((int) pr->onsets.size()) + " golpes exactos en un compas");
        eng.stop();
    }

    // ---- Grabacion con Timing Correct en la entrada
    {
        SequencerEngine eng;
        eng.prepare (sr, 512);
        eng.countInBars = 0;
        eng.timingCorrect.division = Division::q16;
        eng.timingCorrect.swing = 50;
        eng.setTempo (90.0);
        eng.start (0, true);
        AudioBuffer<float> buf (2, 512);
        const double spt = sr * 60.0 / (90.0 * 96.0);
        // avanzar hasta el tick 29 y golpear el pad (debe quedar en el tick 24)
        int64 rendered = 0;
        while (rendered < (int64) (spt * 29)) { eng.renderBlock (buf, 64, rendered); rendered += 64; }
        eng.padInput (5, 90);
        eng.renderBlock (buf, 64, rendered);
        rendered += 64;
        while (rendered < (int64) (spt * 60)) { eng.renderBlock (buf, 64, rendered); rendered += 64; }
        eng.padInput (5, 0);
        eng.renderBlock (buf, 64, rendered);
        eng.stop();
        const auto& notes = eng.currentSequence().tracks[0].notes;
        check (notes.size() == 1 && notes[0].tick == 24 && notes[0].note == 41 && notes[0].velocity == 90,
               "Grabacion: golpe en el tick ~29 cuantizado a 1/16 -> tick " + String (notes.empty() ? -1 : (int) notes[0].tick));
        check (! notes.empty() && notes[0].length >= 30 && notes[0].length <= 40, "Grabacion: duracion de la nota segun la pulsacion");

        String err;
        auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("syntri-seq-test-" + String::toHexString (Random::getSystemRandom().nextInt64()) + ".mid");
        check (eng.exportMidi (f, err), "Exportar .mid " + err);
        FileInputStream in (f);
        MidiFile mf;
        check (mf.readFrom (in) && mf.getTimeFormat() == 96, "MIDI exportado a 96 PPQ");
        f.deleteFile();
    }

    // ---- Motores 60 / 3000
    {
        AudioBuffer<float> sine (1, 44100);
        for (int i = 0; i < 44100; ++i) sine.setSample (0, i, 0.9f * (float) std::sin (MathConstants<double>::twoPi * 440.0 * i / 44100.0));
        auto s60 = getSpec (EngineModel::model60);
        auto c60 = convertForEngine (sine, 44100.0, s60);
        std::set<float> lv;
        for (int i = 0; i < c60.getNumSamples(); ++i) lv.insert (c60.getSample (0, i));
        check (c60.getNumSamples() == 40000, "Modelo 60: remuestreo a 40 kHz (" + String (c60.getNumSamples()) + " muestras/s)");
        check (lv.size() <= 4096, "Modelo 60: como maximo 4096 niveles (12 bits): " + String ((int) lv.size()));
        auto s60l = getSpec (EngineModel::model60, true);
        check (std::abs (quantizeSample (0.3001f, s60l) - std::round (0.3001f * 2048.0f) / 2048.0f) < 1e-7f, "Modelo 60 lineal: paso de 1/2048");
        check (std::abs (quantizeSample (0.001f, s60) - 0.001f) < std::abs (quantizeSample (0.001f, s60l) - 0.001f) + 1e-9f,
               "Modelo 60 no lineal: mas resolucion en niveles bajos que el lineal");
        auto s3k = getSpec (EngineModel::model3000);
        auto c3k = convertForEngine (sine, 44100.0, s3k);
        check (c3k.getNumSamples() == 44100 && std::abs (c3k.getSample (0, 1000) * 32768.0f - std::round (c3k.getSample (0, 1000) * 32768.0f)) < 1e-3f,
               "Modelo 3000: 44,1 kHz y 16 bits lineales");
        check (s60.voices == 16 && s3k.voices == 32, "Polifonia 16 (60) y 32 (3000)");

        // Filtro de 12 dB/oct del modelo 3000
        auto gainAt = [&] (double f) {
            VoiceFilter vf;
            vf.setup (44100.0, 1000.0f, 0.0f);
            float pk = 0;
            for (int i = 0; i < 44100; ++i)
            {
                const float y = vf.process ((float) std::sin (MathConstants<double>::twoPi * f * i / 44100.0));
                if (i > 22050) pk = jmax (pk, std::abs (y));
            }
            return Decibels::gainToDecibels (pk);
        };
        const float g4k = gainAt (4000.0), g8k = gainAt (8000.0);
        check (std::abs ((g4k - g8k) - 12.0f) < 2.0f, "Filtro 3000: pendiente de 12 dB/octava (" + String (g4k - g8k, 1) + " dB entre 4 y 8 kHz)");

        PadSampler ps;
        ps.prepare (44100.0, 512);
        ps.setEngine (s60);
        ps.loadDefaultKit();
        for (int p = 0; p < 16; ++p) ps.noteOn (36 + p, 100); // 16 pads ...
        for (int p = 0; p < 4; ++p) ps.noteOn (36 + 6 + p, 100); // ... + 4 mas
        AudioBuffer<float> out (2, 64);
        out.clear();
        ps.render (out, 0, 64);
        check (ps.getActiveVoices() == 16, "Modelo 60: maximo 16 voces simultaneas (" + String (ps.getActiveVoices()) + ")");
        check (out.getMagnitude (0, 0, 64) > 0.0f, "El kit por defecto suena");
    }

    // ---- Arpegiador: Do-Mi-Sol hacia arriba en 1/16, exacto en la rejilla
    {
        SequencerEngine eng;
        eng.prepare (sr, 512);
        auto probe = std::make_unique<Probe>();
        auto* pr = probe.get();
        eng.selectedChannel = eng.addInstrument (std::move (probe));
        eng.setTempo (100.0);
        eng.arpOn = true;
        eng.arpMode = (int) ArpMode::up;
        eng.arpOctaves = 2;
        eng.timingCorrect.swing = 50;
        eng.start (0, false);
        AudioBuffer<float> buf (2, 512);
        eng.keyInput (64, 100); eng.keyInput (60, 100); eng.keyInput (67, 100);
        const double spt = sr * 60.0 / (100.0 * 96.0);
        while (pr->elapsed < (int64) (spt * 24 * 7)) eng.renderBlock (buf, 128, 0);
        const int expected[] = { 60, 64, 67, 72, 76, 79, 60 };
        bool ok = pr->onsets.size() >= 7;
        for (size_t k = 0; ok && k < 7; ++k)
            ok = pr->onsets[k].second == expected[k] && pr->onsets[k].first == (int64) std::floor (k * 24 * spt + 0.5);
        check (ok, "Arpegiador arriba 2 octavas: Do Mi Sol Do Mi Sol, exacto a la muestra");
        eng.stop();
    }


    // ---- Grabar desde el controlador USB: Timing Correct al momento (rejilla del motor) y FULL LEVEL / sensibilidad
    {
        auto recordOne = [&] (int velMode, int inVel, int64& tickOut, int& velOut) {
            SequencerEngine eng;
            eng.prepare (sr, 512);
            eng.metronome = false;
            const int ch = eng.addInstrument (std::make_unique<Probe>());
            eng.selectedChannel = ch;
            eng.setTempo (120.0);
            eng.timingCorrect.division = Division::q16;
            eng.timingCorrect.swing = 50;
            eng.timingCorrect.strength = 100;
            eng.velocityMode = velMode;
            eng.countInBars = 0;
            eng.start (0, true);
            AudioBuffer<float> buf (2, 128);
            // golpe tarde: 1/16 = 24 ticks; se toca a los ~31 ticks (fuera de la rejilla)
            const double spt = sr * 60.0 / (120.0 * 96.0);
            while (eng.getCurrentTick() < 31) eng.renderBlock (buf, 128, 0);
            juce::ignoreUnused (spt);
            eng.getMidiCollector().addMessageToQueue (MidiMessage::noteOn (1, 60, (uint8) inVel).withTimeStamp (Time::getMillisecondCounterHiRes() * 0.001));
            for (int b = 0; b < 20; ++b) eng.renderBlock (buf, 128, 0);
            eng.getMidiCollector().addMessageToQueue (MidiMessage::noteOff (1, 60).withTimeStamp (Time::getMillisecondCounterHiRes() * 0.001));
            for (int b = 0; b < 20; ++b) eng.renderBlock (buf, 128, 0);
            eng.stop();
            eng.mergeRecorded();
            tickOut = -1; velOut = -1;
            for (auto& n : eng.currentSequence().tracks[(size_t) ch].notes) { tickOut = n.tick; velOut = n.velocity; }
        };
        int64 t1, t2; int v1, v2, v3; int64 t3;
        recordOne (3, 40, t1, v1);   // FULL LEVEL
        recordOne (0, 40, t2, v2);   // sensible
        recordOne (2, 40, t3, v3);   // dura
        check (t1 >= 0 && t1 % 24 == 0 && t2 % 24 == 0 && v1 == 127 && v2 == 40 && v3 < 40,
               "Grabar del controlador USB: cuantizado al momento a 1/16 (tick " + String (t1) + ") y FULL LEVEL = 127 / sensible = " + String (v2) + " / dura = " + String (v3));
    }
    // ---- Playlist / modo cancion
    {
        SequencerEngine eng;
        eng.prepare (sr, 512);
        auto probe = std::make_unique<Probe>();
        auto* pr = probe.get();
        const int ch = eng.addInstrument (std::move (probe));
        auto& v = eng.edit();
        v[0].bars = 1;
        Sequence s2; s2.bars = 1; v.push_back (s2);
        eng.ensureTracks();
        Note a; a.tick = 0; a.note = 60; a.id = eng.nextNoteId(); v[0].tracks[(size_t) ch].notes.push_back (a);
        Note b; b.tick = 48; b.note = 62; b.id = eng.nextNoteId(); v[1].tracks[(size_t) ch].notes.push_back (b);
        eng.editSong().clips = { mkClip (0, 0, 0, 2, 1), mkClip (1, 1, 2, 1, 2) };
        eng.songMode = true;
        eng.setTempo (120.0);
        eng.commit();
        check (eng.getPlayLength() == 3 * 384, "Cancion: duracion = fin del ultimo bloque (3 compases)");
        eng.start (0, false);
        AudioBuffer<float> buf (2, 512);
        const double spt = sr * 60.0 / (120.0 * 96.0);
        while (pr->elapsed < (int64) (spt * 3 * 384)) eng.renderBlock (buf, 300, 0);
        bool ok = pr->onsets.size() == 3;
        const int64 ticks[] = { 0, 384, 816 };
        const int notes[] = { 60, 60, 62 };
        for (size_t k = 0; ok && k < 3; ++k)
            ok = pr->onsets[k].second == notes[k] && pr->onsets[k].first == (int64) std::floor (ticks[k] * spt + 0.5);
        check (ok, "Cancion: patron 1 repetido en su bloque y patron 2 encadenado, exactos a la muestra (" + String ((int) pr->onsets.size()) + " notas)");
        eng.stop();
    }

    // ---- Bucles: el audio de una maquina exportada (una nota que dura todo) se repite en el patron, en la cancion, en una zona y por pista
    {
        SequencerEngine eng;
        eng.prepare (sr, 512);
        eng.metronome = false; eng.countInBars = 0; eng.setTempo (120.0);
        const int bar = (int) (sr * 2.0);
        auto make = [&] (std::vector<double> hz) { auto c = std::make_unique<SampleChannel>(); c->prepare (sr, 512); AudioBuffer<float> b (1, bar * (int) hz.size()); for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.5f * (float) std::sin (MathConstants<double>::twoPi * hz[(size_t) (i / bar)] * (i % bar) / sr)); c->setSample (std::move (b), sr, "audio"); return c; };
        const int ca = eng.addInstrument (make ({ 200, 400, 800, 1600 })), cb = eng.addInstrument (make ({ 3000 }));
        auto& v = eng.edit(); v[0].bars = 4; v.push_back (Sequence()); v[1].bars = 1; eng.ensureTracks();
        Note n; n.note = 60; n.velocity = 100; n.length = 4 * 384; n.id = eng.nextNoteId(); v[0].tracks[(size_t) ca].notes.push_back (n);
        n.length = 384; n.id = eng.nextNoteId(); v[1].tracks[(size_t) cb].notes.push_back (n);
        // frecuencia dominante de cada compas entre las cinco posibles
        auto listen = [&] (int bars, bool second = false) {
            std::vector<int> out; AudioBuffer<float> all (2, bars * bar), buf (2, 441); eng.start (eng.playStart(), false);
            for (int at = 0; at < all.getNumSamples(); at += 441) { eng.renderBlock (buf, 441, 0); all.copyFrom (0, at, buf, 0, 0, jmin (441, all.getNumSamples() - at)); }
            eng.stop();
            for (int b = 0; b < bars; ++b) { double best = 0.02; int f = 0; for (int hz : { 200, 400, 800, 1600, 3000 }) { if ((hz == 3000) != second) continue; double re = 0, im = 0; for (int i = bar / 4; i < bar * 3 / 4; ++i) { const double w = MathConstants<double>::twoPi * hz * i / sr, x = all.getSample (0, b * bar + i); re += x * std::cos (w); im += x * std::sin (w); } const double m = std::sqrt (re * re + im * im) / (bar / 4.0); if (m > best) { best = m; f = hz; } } out.push_back (f); }
            return out;
        };
        auto text = [] (const std::vector<int>& x) { String t; for (int i : x) t << i << " "; return t.trim(); };
        eng.commit();
        auto r = listen (9); check (r == std::vector<int> { 200, 400, 800, 1600, 200, 400, 800, 1600, 200 }, "Bucle del patron con audio exportado: " + text (r));
        eng.editSong().clips = { mkClip (0, 0, 0, 4, 1), mkClip (1, 1, 0, 1, 2) }; eng.songMode = true; eng.commit();
        r = listen (6); check (r == std::vector<int> { 200, 400, 800, 1600, 200, 400 }, "Bucle de la cancion en la Playlist: " + text (r));
        eng.editSong().loopStart = 384; eng.editSong().loopEnd = 3 * 384; eng.commit();
        r = listen (5); check (r == std::vector<int> { 400, 800, 400, 800, 400 }, "Bucle global de una zona (compases 2-3), entrando a mitad del audio: " + text (r));
        eng.editSong().loopEnd = 0; eng.editSong().trackLoop[1] = { true, 0, 384 }; eng.commit();
        r = listen (6, true); check (r == std::vector<int> { 3000, 3000, 3000, 3000, 3000, 3000 }, "Bucle propio de una pista de 1 compas bajo otra de 4: " + text (r));
        r = listen (6); check (r == std::vector<int> { 200, 400, 800, 1600, 200, 400 }, "...y la otra pista sigue igual: " + text (r));
        eng.editSong().trackLoop[0] = { true, 384, 768 }; eng.editSong().trackLoop[1].on = false; eng.editSong().clips.push_back (mkClip (1, 2, 5, 1, 3)); eng.commit();
        r = listen (6); check (r == std::vector<int> { 200, 400, 400, 400, 400, 400 }, "Bucle de pista en mitad de su audio (compas 2), hasta el final de la cancion: " + text (r));
        eng.editSong().trackLoop[0].on = false; eng.editSong().clips = { mkClip (0, 0, 0, 4, 1) }; eng.editSong().clips[0].offset = 768; eng.editSong().clips[0].length = 768; eng.commit();
        r = listen (3); check (r == std::vector<int> { 800, 1600, 800 }, "Un bloque de audio cortado suena desde su punto de corte: " + text (r));
        eng.editSong().loop = false; eng.commit(); r = listen (3); check (r == std::vector<int> { 800, 1600, 0 }, "Con el bucle apagado, la cancion para al final: " + text (r));
        eng.editSong().loop = true; eng.editSong().loopStart = 0; eng.editSong().loopEnd = 384; eng.renderPasses = 1; eng.commit(); r = listen (3); check (r == std::vector<int> { 800, 1600, 0 }, "Al exportar sale la cancion entera aunque haya zona de bucle: " + text (r)); eng.renderPasses = 0;
        { SequencerEngine e2; e2.prepare (sr, 512); e2.addInstrument (make ({ 500 })); e2.edit()[0].bars = 1; e2.edit().push_back (Sequence()); e2.edit()[1].bars = 1; e2.ensureTracks(); Note q; q.note = 60; q.length = 24; q.id = 1; e2.edit()[0].tracks[0].notes.push_back (q); e2.edit()[1].tracks[1].notes.push_back (q); e2.editSong().clips = { mkClip (0, 0, 0, 1, 1), mkClip (1, 1, 0, 4, 2) }; e2.editSong().trackLoop[0] = { true, 0, 384 }; e2.songMode = true;
          const auto f = File::createTempFile (".btx"); String err; e2.editSong().loopStart = 384; e2.editSong().loopEnd = 768; check (BeatProject::save (e2, f, err), "Guardar un proyecto con bucles " + err); SequencerEngine e3; e3.prepare (sr, 512); AudioFormatManager fm; fm.registerBasicFormats(); check (BeatProject::load (e3, f, fm, {}, err) && e3.getSong().loopOf (0).active() && e3.getSong().loopEnd == 768 && e3.getSong().loop, "Los bucles se guardan en el proyecto " + err); f.deleteFile();
          const auto v2 = flattenArrangement (e2, true); check (v2.count (0) > 0 && v2.at (0).size() == 4 && v2.at (0)[3].tick == 1152, "Al exportar a otro DAW, la pista en bucle sale desplegada"); }
        eng.editSong().clips = { mkClip (0, 0, 0, 4, 1), mkClip (1, 1, 0, 3, 2) }; eng.editSong().trackLoop[0] = { true, 0, 4 * 384 }; eng.editSong().trackLoop[1] = { true, 0, 3 * 384 }; check (eng.getSong().lengthBars() == 12, "Dos pistas en bucle de 4 y 3 compases: vuelven a coincidir a los 12");
    }

    // ---- Playlist avanzada (Hito 20): bloques por canal, posicion fina, automatizacion de cancion, dividir, cuantizar
    {
        SequencerEngine eng;
        eng.prepare (sr, 512);
        eng.metronome = false;
        auto pa = std::make_unique<Probe>(); auto* pra = pa.get();
        auto pb = std::make_unique<Probe>(); auto* prb = pb.get();
        const int ca = eng.addInstrument (std::move (pa)), cb = eng.addInstrument (std::move (pb));
        auto& v = eng.edit();
        v[0].bars = 1;
        eng.ensureTracks();
        Note n1; n1.tick = 0; n1.note = 60; n1.id = eng.nextNoteId(); v[0].tracks[(size_t) ca].notes.push_back (n1);
        Note n2; n2.tick = 0; n2.note = 48; n2.id = eng.nextNoteId(); v[0].tracks[(size_t) cb].notes.push_back (n2);
        // canal A en el compas 1; canal B solo, empezando en la negra 2 (posicion fina)
        auto c1 = mkClip (0, 0, 0, 1, 1); c1.channel = ca;
        auto c2 = mkClip (0, 1, 0, 1, 2); c2.channel = cb; c2.start = PPQ;
        eng.editSong().clips = { c1, c2 };
        eng.editSong().loop = false;
        // automatizacion de la cancion: volumen del canal B a 0 en todo el tema
        SeqAutomation au; au.channel = cb; au.param = "vol"; au.points = { { 0, 0.0f } };
        eng.editSong().automation = { au };
        eng.songMode = true;
        eng.setTempo (120.0);
        eng.commit();
        check (eng.getPlayLength() == 2 * 384, "Cancion: el bloque que empieza en la negra 2 alarga el tema a 2 compases");
        eng.start (0, false);
        AudioBuffer<float> buf (2, 512);
        const double spt = sr * 60.0 / (120.0 * 96.0);
        while (pra->elapsed < (int64) (spt * 2 * 384)) eng.renderBlock (buf, 256, 0);
        eng.stop();
        check (pra->onsets.size() == 1 && pra->onsets[0].second == 60, "Bloque por canal: el canal A solo suena en su bloque (" + String ((int) pra->onsets.size()) + ")");
        check (prb->onsets.size() == 1 && prb->onsets[0].second == 48 && std::abs ((double) prb->onsets[0].first - std::floor (PPQ * spt + 0.5)) <= 1.0,
               "Bloque por canal en posicion fina (negra 2), exacto a la muestra");
        check (eng.channelVolume[(size_t) cb].load() < 0.01f, "Automatizacion de la cancion aplicada al volumen del canal");

        // dividir un bloque completo por canales
        eng.editSong().clips = { mkClip (0, 3, 0, 1, 10) };
        eng.editSong().clips[0].id = 10;
        const int made = splitClipByChannels (eng, 10, false);
        bool chansOk = made == 2;
        for (auto& c : eng.getSong().clips) chansOk = chansOk && (c.channel == ca || c.channel == cb);
        check (chansOk && eng.getSong().clips[0].track != eng.getSong().clips[1].track, "Dividir por canales: un bloque por canal en pistas distintas");

        // cuantizar
        Song sg;
        PlaylistClip q; q.start = 400; q.length = 350; sg.clips = { q };
        SeqAutomation qa; qa.points = { { 100, 0.2f }, { 380, 0.7f } }; sg.automation = { qa };
        quantizeSong (sg, 384);
        check (sg.clips[0].start == 384 && sg.clips[0].length == 384 && sg.automation[0].points.size() == 2 && sg.automation[0].points[1].first == 384,
               "Cuantizar la Playlist a la rejilla de compas");

        // en modo cancion REC no graba notas (graba automatizacion)
        eng.start (0, true);
        check (eng.isRecording() && ! eng.recordingNotes() && eng.songMode.load(), "Modo cancion: REC graba automatizacion sin salir del modo cancion");
        eng.stop();

        // cambiar el instrumento de un canal conserva sus notas
        eng.replaceInstrument (ca, createNativeSynth ("bass303"));
        check (dynamic_cast<ParamInstrument*> (eng.getInstrument (ca)) != nullptr && eng.getSequences()[0].tracks[(size_t) ca].notes.size() == 1,
               "Cambiar el instrumento del canal desde el rack conserva las notas");
    }
    {
        SequencerEngine eng;
        eng.prepare (sr, 512);
        eng.addDefaultInstruments();
        bool ok = eng.getNumInstruments() == 4;
        for (int c = 1; ok && c < 4; ++c) ok = dynamic_cast<ParamInstrument*> (eng.getInstrument (c)) != nullptr;
        check (ok, "Proyecto nuevo: Bajo 303, FM DX100 y Pluck en el Channel Rack");
    }

    // ---- Instrumentos nativos nuevos (Hito 21): Workstation, Sinte LA y cajas de ritmos 808/909/707
    {
        for (auto id : { "ws", "la", "cs01" })
        {
            auto proto = createNativeSynth (id);
            bool allOk = proto != nullptr;
            String bad;
            for (auto& pr : proto->getPresets())
            {
                auto syn = createNativeSynth (id);
                syn->prepare (sr, 512);
                syn->applyPreset (pr.name);
                for (int nn : { 48, 60, 64, 67 }) syn->noteOn (nn, 100);
                AudioBuffer<float> o (2, 22050);
                o.clear();
                for (int p0 = 0; p0 < 22050; p0 += 512) syn->render (o, p0, jmin (512, 22050 - p0));
                const float pk = o.getMagnitude (0, 22050);
                bool finite = true;
                for (int i = 0; i < 22050; ++i) finite = finite && std::isfinite (o.getSample (0, i));
                if (! finite || pk < 0.01f || pk > 4.0f) { allOk = false; bad << pr.name << " (" << String (pk, 3) << ") "; }
            }
            check (allOk, String (String (id) == "ws" ? "Workstation" : String (id) == "la" ? "Sinte LA" : "Mono CS-01") + ": " + String ((int) proto->getPresets().size())
                              + " presets suenan sin saturar ni NaN " + bad);
        }
        // afinacion: la Workstation en sierra toca la nota correcta (La 440)
        {
            auto ws = createNativeSynth ("ws");
            ws->prepare (sr, 512);
            ws->applyPreset ("Lead: Cuadrada");
            ws->set ("vib", 0.0f);
            ws->set ("chorus", 0.0f);
            ws->set ("reverb", 0.0f);
            ws->noteOn (69, 100);
            AudioBuffer<float> o (2, 8192);
            o.clear();
            ws->render (o, 0, 8192);
            const float* x = o.getReadPointer (0);
            double best = -1e30; int lag = 0;
            for (int l = 60; l < 160; ++l)
            {
                double c = 0;
                for (int i = 2000; i < 6000; ++i) c += (double) x[i] * x[i + l];
                if (c > best) { best = c; lag = l; }
            }
            const double hz = sr / lag;
            check (std::abs (hz - 440.0) < 6.0, "Workstation afinada: La4 = " + String (hz, 1) + " Hz");
        }
        {
            CS01Synth cs;
            cs.prepare (sr, 512);
            cs.applyPreset ("Lead de sierra");
            cs.set ("modVco", 0.0f); cs.set ("drift", 0.0f); cs.set ("cutoff", 8000.0f);
            cs.noteOn (57, 100); // La3 en 8' = 220 Hz
            AudioBuffer<float> o (2, 8192); o.clear();
            cs.render (o, 0, 8192);
            const float* x = o.getReadPointer (0);
            double best = -1e30; int lag = 0;
            for (int l = 120; l < 320; ++l) { double c = 0; for (int i = 2000; i < 6000; ++i) c += (double) x[i] * x[i + l]; if (c > best) { best = c; lag = l; } }
            const double hz = sr / lag;
            cs.set ("feet", 1.0f); // 16': una octava abajo
            cs.allNotesOff(); cs.noteOn (57, 100);
            AudioBuffer<float> o2 (2, 8192); o2.clear(); cs.render (o2, 0, 8192);
            const float* y = o2.getReadPointer (0);
            double best2 = -1e30; int lag2 = 0;
            for (int l = 300; l < 500; ++l) { double c = 0; for (int i = 2000; i < 6000; ++i) c += (double) y[i] * y[i + l]; if (c > best2) { best2 = c; lag2 = l; } }
            check (std::abs (hz - 220.0) < 3.0 && std::abs (sr / lag2 - 110.0) < 2.0, "Mono CS-01: afinacion 8' = " + String (hz, 1) + " Hz y 16' = " + String (sr / lag2, 1) + " Hz");
            // monofonico con prioridad a la ultima nota
            cs.allNotesOff(); cs.noteOn (60, 100); cs.noteOn (64, 100); cs.noteOff (64);
            check (cs.getActiveVoices() == 1, "Mono CS-01: monofonico, al soltar vuelve a la nota mantenida");
        }
        // rendimiento: 16 voces de pad durante 1 s
        {
            auto ws = createNativeSynth ("ws");
            ws->prepare (sr, 512);
            ws->applyPreset ("Pad: Supersierra trance");
            for (int i = 0; i < 16; ++i) ws->noteOn (48 + i, 90);
            AudioBuffer<float> o (2, 512);
            const auto t0 = Time::getMillisecondCounterHiRes();
            for (int b = 0; b < (int) (sr / 512); ++b) { o.clear(); ws->render (o, 0, 512); }
            const auto ms = Time::getMillisecondCounterHiRes() - t0;
            check (ms < 1000.0, "Workstation: 16 voces de supersierra en tiempo real (" + String (ms, 0) + " ms por segundo de audio)");
        }
        for (auto id : { "dm808", "dm909", "dm707" })
        {
            auto dm = createNativeSynth (id);
            dm->prepare (sr, 512);
            bool ok = true;
            String bad;
            for (int d = 0; d < DrumMachine::numDrums; ++d)
            {
                dm->allNotesOff();
                dm->set ("keymap", 1.0f); // General MIDI
                dm->noteOn (DrumMachine::noteForDrum (d), 110);
                AudioBuffer<float> o (2, 8820);
                o.clear();
                for (int p0 = 0; p0 < 8820; p0 += 512) dm->render (o, p0, jmin (512, 8820 - p0));
                const float pk = o.getMagnitude (0, 8820);
                if (! std::isfinite (pk) || pk < 0.02f || pk > 3.0f) { ok = false; bad << DrumMachine::drumName (d) << "=" << String (pk, 3) << " "; }
            }
            check (ok, dm->getTypeName() + ": los " + String ((int) DrumMachine::numDrums) + " sonidos suenan " + bad);
        }
        {
            DrumMachine dm (DrumMachine::m808);
            dm.applyPreset ("808 trap (bombo largo)");
            dm.set ("keymap", 1.0f); // General MIDI: 42 = charles cerrado, 46 = abierto
            const auto kickBuf = dm.renderHit (DrumMachine::kick, sr);
            check (kickBuf.getNumSamples() > (int) (sr * 0.8) && DrumMachine::drumForNote (36) == DrumMachine::kick && DrumMachine::drumForNote (42) == DrumMachine::closedHat
                       && DrumMachine::drumForNote (60) == DrumMachine::kick,
                   "808: bombo largo para pads (" + String (kickBuf.getNumSamples() / sr, 2) + " s) y mapa de notas GM");
            // el charles cerrado corta al abierto
            auto tailAfter = [&] (bool closeIt) {
                dm.prepare (sr, 512);
                dm.noteOn (46, 110);
                AudioBuffer<float> o (2, 17640); o.clear();
                dm.render (o, 0, 2205);
                if (closeIt) dm.noteOn (42, 110);
                dm.render (o, 2205, 17640 - 2205);
                return o.getMagnitude (13230, 4410);
            };
            const float openTail = tailAfter (false), choked = tailAfter (true);
            check (openTail > 0.005f && choked < openTail * 0.05f, "808: el charles cerrado corta al abierto (" + String (openTail, 4) + " -> " + String (choked, 5) + ")");
        }
    }

    {
        SequencerEngine eng;
        eng.prepare (sr, 512);
        BeatProject::loadDrumKitToPads (eng, "dm909", "909 house", 16);
        const auto p0 = eng.getDrumSampler().getPad (16), p2 = eng.getDrumSampler().getPad (18);
        check (p0.hasSound() && p0.sourcePath.startsWith ("synth:dm909") && p0.name.contains ("Bombo") && p2.muteGroup == 1,
               "Kit 909 cargado en los pads del banco B (" + p0.name + ")");
    }

    // ---- Groove (Hito 22): plantillas, analisis de loops y aplicacion precisa al reproducir
    {
        const auto sw58 = swingGroove ("t", 58.0f, 16, 0);
        int v = 100;
        const double a = applyGroove (sw58, 24, 1.0f, 0.0f, v), b0 = applyGroove (sw58, 0, 1.0f, 0.0f, v), half = applyGroove (sw58, 24, 0.5f, 0.0f, v);
        check (std::abs (a - 27.84) < 1e-6 && b0 == 0.0 && std::abs (half - 25.92) < 1e-6, "Groove swing 58%: la 2a semicorchea se atrasa 3.84 ticks (al 50 %: 1.92)");
        const auto sp = swingGroove ("sp", 58.0f, 16, 24);
        const double q = applyGroove (sp, 26, 1.0f, 0.0f, v);
        check (std::abs (q - 28.0) < 1e-6, "Groove SP-1200: resolucion de 24 PPQ (26 + 3.84 -> 28 ticks)");
        check (factoryGrooves().size() >= 15, "Biblioteca de grooves de fabrica (" + String ((int) factoryGrooves().size()) + ")");

        // loop sintetico: 2 compases a 93 BPM, semicorcheas con swing 60 % y acentos
        const double bpm = 93.0, rate = 44100.0;
        const double sixteenth = 60.0 / bpm / 4.0;
        const int total = (int) std::llround (2 * 16 * sixteenth * rate);
        AudioBuffer<float> loop (2, total);
        loop.clear();
        Random rr (7);
        for (int k = 0; k < 32; ++k)
        {
            const double tsec = k * sixteenth + ((k % 2) ? 0.1 * 2 * sixteenth : 0.0);
            const int st = (int) std::llround (tsec * rate);
            const float amp = (k % 4 == 0) ? 0.9f : (k % 2 ? 0.35f : 0.6f);
            for (int i = 0; i < (int) (0.04 * rate) && st + i < total; ++i)
            {
                const float s = amp * (rr.nextFloat() * 2.0f - 1.0f) * std::exp (-(float) i / (float) (0.006 * rate));
                loop.setSample (0, st + i, loop.getSample (0, st + i) + s);
                loop.setSample (1, st + i, loop.getSample (1, st + i) + s);
            }
        }
        const auto an = analyzeLoop (loop, rate);
        float maxErr = 0;
        for (int k = 1; k < an.groove.numSteps(); k += 2) maxErr = jmax (maxErr, std::abs (an.groove.offset[(size_t) k] - 4.8f));
        check (std::abs (an.bpm - 93.0) < 0.3 && an.bars == 2 && an.groove.stepsPerBar == 16 && an.onsets == 32,
               "Analisis de loop: " + String (an.bpm, 2) + " BPM, " + String (an.bars) + " compases, rejilla " + String (an.groove.stepsPerBar) + ", " + String (an.onsets) + " golpes");
        check (std::abs (an.groove.swingPercent() - 60.0f) < 1.0f && maxErr < 0.5f,
               "Analisis de loop: swing " + String (an.groove.swingPercent(), 2) + " % (60 %), error maximo por nota " + String (maxErr, 2) + " ticks");
        check (an.groove.velocity[0] > an.groove.velocity[1] && an.groove.velocity[0] > an.groove.velocity[2], "Analisis de loop: dinamica (acentos) por paso");

        // reproduccion con groove por canal, exacta a la muestra y en bloques pequenos
        SequencerEngine eng;
        eng.prepare (sr, 64);
        eng.metronome = false;
        auto probe = std::make_unique<Probe>();
        auto* pr = probe.get();
        const int ch = eng.addInstrument (std::move (probe));
        eng.edit()[0].bars = 1;
        eng.ensureTracks();
        Note n1; n1.tick = 24; n1.note = 60; n1.id = eng.nextNoteId(); eng.edit()[0].tracks[(size_t) ch].notes.push_back (n1);
        eng.grooves.push_back (sw58);
        eng.channelGroove[(size_t) ch] = { (int) eng.grooves.size() - 1, 1.0f, 0.0f };
        eng.setTempo (120.0);
        eng.commit();
        eng.start (0, false);
        AudioBuffer<float> bb (2, 64);
        const double spt = sr * 60.0 / (120.0 * 96.0);
        while (pr->elapsed < (int64) (spt * 60)) eng.renderBlock (bb, 64, 0);
        eng.stop();
        const double expect = 27.84 * spt;
        check (pr->onsets.size() == 1 && std::abs ((double) pr->onsets[0].first - expect) <= 1.5,
               "Groove por canal al reproducir: nota en " + String (pr->onsets.empty() ? -1 : (int) pr->onsets[0].first) + " (esperado " + String (expect, 1) + " muestras)");
        // groove por bloque de la Playlist: -1 lo quita
        eng.channelGroove[(size_t) ch].groove = -1;
        check (eng.grooves.size() > factoryGrooves().size(), "Biblioteca de grooves ampliable con plantillas analizadas");
    }

    // ---- Motores de secuenciador (Hito 23): resolucion del reloj del modelo
    {
        SequencerEngine eng;
        eng.prepare (sr, 64);
        eng.metronome = false;
        auto probe = std::make_unique<Probe>();
        auto* pr = probe.get();
        const int ch = eng.addInstrument (std::move (probe));
        eng.edit()[0].bars = 1;
        eng.ensureTracks();
        Note n1; n1.tick = 26; n1.note = 60; n1.id = eng.nextNoteId(); eng.edit()[0].tracks[(size_t) ch].notes.push_back (n1);
        eng.setEngineModel (EngineModel::sp1200);
        check (eng.getEngineSpec().seqPPQ == 24 && std::abs (eng.getEngineSpec().sampleRate - 26040.0) < 1.0 && eng.getEngineSpec().bits == 12,
               "Motor SP-1200: 12 bits, 26,04 kHz, 24 PPQ");
        eng.setTempo (120.0);
        eng.commit();
        eng.start (0, false);
        AudioBuffer<float> bb (2, 64);
        const double spt = sr * 60.0 / (120.0 * 96.0);
        while (pr->elapsed < (int64) (spt * 60)) eng.renderBlock (bb, 64, 0);
        eng.stop();
        check (pr->onsets.size() == 1 && std::abs ((double) pr->onsets[0].first - 28.0 * spt) <= 1.5,
               "Motor SP-1200: la nota del tick 26 suena en la rejilla de 24 PPQ (tick 28)");
        for (auto m : { EngineModel::asr10, EngineModel::m1, EngineModel::triton, EngineModel::model3000 })
        {
            const auto sp = getSpec (m);
            check (sp.sampleRate > 0 && sp.voices > 0 && sp.seqPPQ >= 48, "Motor " + sp.name);
        }
    }

    // ---- Grabacion en vivo compensada (Hito 24): la nota queda donde el musico la oyo
    {
        SequencerEngine eng;
        eng.prepare (sr, 256);
        eng.metronome = false;
        eng.countInBars = 0;
        eng.timingCorrect.division = Division::off;
        const int ch = eng.addInstrument (std::make_unique<Probe>());
        eng.edit()[0].bars = 2;
        eng.ensureTracks();
        eng.selectedChannel = ch;
        eng.setTempo (120.0);
        eng.commit();
        const double spt = sr * 60.0 / (120.0 * 96.0);
        eng.liveRecordCompSamples = (int) std::llround (spt * 10.0); // 10 ticks de latencia de salida
        eng.start (0, true);
        AudioBuffer<float> bb (2, 256);
        int64 rendered = 0;
        while (rendered < (int64) (spt * 200)) { eng.renderBlock (bb, 256, 0); rendered += 256; }
        const int64 pressedAt = rendered; // el bloque siguiente empieza aqui
        auto send = [&] (MidiMessage m) {
            m.setTimeStamp (Time::getMillisecondCounterHiRes() * 0.001);
            eng.getMidiCollector().addMessageToQueue (m);
            eng.renderBlock (bb, 256, 0);
            rendered += 256;
        };
        send (MidiMessage::noteOn (1, 64, (uint8) 100));
        for (int i = 0; i < 40; ++i) { eng.renderBlock (bb, 256, 0); rendered += 256; }
        send (MidiMessage::noteOff (1, 64));
        eng.stop();
        const auto& notes = eng.getSequences()[0].tracks[(size_t) ch].notes;
        const int64 expected = (int64) std::floor ((double) (pressedAt - eng.liveRecordCompSamples.load()) / spt);
        check (notes.size() == 1 && std::abs (notes[0].tick - expected) <= 1,
               "Grabacion en vivo compensada: nota en el tick " + String (notes.empty() ? -1 : notes[0].tick) + " (oida en " + String (expected) + ")");
    }

    // ---- Reloj del secuenciador (Hito 24): sin deriva en sesiones largas y sin saltos al cambiar el tempo
    {
        SequencerEngine eng;
        eng.prepare (sr, 512);
        eng.metronome = false;
        auto probe = std::make_unique<Probe>();
        auto* pr = probe.get();
        const int ch = eng.addInstrument (std::move (probe));
        eng.edit()[0].bars = 1;
        eng.ensureTracks();
        for (int b = 0; b < 4; ++b) { Note nn; nn.tick = b * 96; nn.note = 60; nn.length = 10; nn.id = eng.nextNoteId(); eng.edit()[0].tracks[(size_t) ch].notes.push_back (nn); }
        eng.edit()[0].loop = true;
        eng.setTempo (123.45);
        eng.commit();
        eng.start (0, false);
        AudioBuffer<float> bb (2, 512);
        const double spb = sr * 60.0 / 123.45; // muestras por negra
        const int beats = (int) (10.0 * 60.0 * 123.45 / 60.0); // 10 minutos
        while (pr->elapsed < (int64) (spb * (beats + 0.5))) eng.renderBlock (bb, 512, 0);
        eng.stop();
        double maxErr = 0;
        bool countOk = (int) pr->onsets.size() == beats + 1;
        for (size_t i = 0; i < pr->onsets.size(); ++i)
            maxErr = jmax (maxErr, std::abs ((double) pr->onsets[i].first - std::floor (i * spb + 0.5)));
        check (countOk && maxErr <= 1.0, "Reloj: 10 minutos a 123,45 BPM sin deriva (" + String ((int) pr->onsets.size()) + " golpes, error maximo "
                                             + String (maxErr, 1) + " muestras)");
    }
    {
        SequencerEngine eng;
        eng.prepare (sr, 300);
        eng.metronome = false;
        auto probe = std::make_unique<Probe>();
        auto* pr = probe.get();
        const int ch = eng.addInstrument (std::move (probe));
        eng.edit()[0].bars = 1;
        eng.ensureTracks();
        for (int st = 0; st < 16; ++st) { Note nn; nn.tick = st * 24; nn.note = 40 + st; nn.length = 6; nn.id = eng.nextNoteId(); eng.edit()[0].tracks[(size_t) ch].notes.push_back (nn); }
        eng.edit()[0].loop = true;
        eng.setTempo (100.0);
        eng.commit();
        eng.start (0, false);
        AudioBuffer<float> bb (2, 300);
        Random rr (42);
        for (int b = 0; b < 4000; ++b)
        {
            if (b % 7 == 0) eng.setTempo (70.0 + rr.nextFloat() * 110.0); // cambios de tempo continuos
            eng.renderBlock (bb, 300, 0);
        }
        eng.stop();
        bool ordered = true;
        for (size_t i = 1; i < pr->onsets.size(); ++i)
        {
            const int expect = 40 + (int) (i % 16);
            ordered = ordered && pr->onsets[i].second == expect && pr->onsets[i].first > pr->onsets[i - 1].first;
        }
        check (ordered && pr->onsets.size() > 100 && pr->onsets[0].second == 40,
               "Reloj: con cambios de tempo constantes no se salta ni repite ninguna nota (" + String ((int) pr->onsets.size()) + " notas en orden)");
    }

    {
        // bloques de tamano variable (1 a 2048 muestras, como algunos drivers) y tempo cambiante: todas las semicorcheas
        SequencerEngine eng;
        eng.prepare (sr, 2048);
        eng.metronome = false;
        auto probe = std::make_unique<Probe>();
        auto* pr = probe.get();
        const int ch = eng.addInstrument (std::move (probe));
        eng.edit()[0].bars = 1;
        eng.ensureTracks();
        for (int st = 0; st < 16; ++st) { Note nn; nn.tick = st * 24; nn.note = 40 + st; nn.length = 6; nn.id = eng.nextNoteId(); eng.edit()[0].tracks[(size_t) ch].notes.push_back (nn); }
        eng.edit()[0].loop = true;
        eng.setTempo (140.0);
        eng.commit();
        eng.start (0, false);
        AudioBuffer<float> bb (2, 2048);
        Random rr (7);
        for (int b = 0; b < 3000; ++b)
        {
            if (b % 11 == 0) eng.setTempo (60.0 + rr.nextFloat() * 180.0);
            const int nBlock = rr.nextInt ({ 1, 2049 });
            eng.renderBlock (bb, nBlock, 0);
        }
        eng.stop();
        bool ok = pr->onsets.size() > 200;
        for (size_t i = 0; ok && i < pr->onsets.size(); ++i) ok = pr->onsets[i].second == 40 + (int) (i % 16);
        check (ok, "Reloj: bloques de 1 a 2048 muestras con tempo cambiante, " + String ((int) pr->onsets.size()) + " notas sin perder ninguna");
    }

    {
        // CPU: un canal en silencio no se procesa, y despierta con la primera nota
        SequencerEngine eng;
        eng.prepare (sr, 512);
        eng.metronome = false;
        const int ch = eng.addInstrument (createNativeSynth ("ws"));
        eng.selectedChannel = ch;
        AudioBuffer<float> bb (2, 512);
        for (int b = 0; b < 200; ++b) eng.renderIdle (bb, 512);
        const bool idleBefore = eng.getInstrument (ch)->isIdle();
        eng.keyInput (60, 100);
        float pk = 0;
        for (int b = 0; b < 20; ++b) { eng.renderIdle (bb, 512); pk = jmax (pk, bb.getMagnitude (0, 512)); }
        eng.keyInput (60, 0);
        for (int b = 0; b < 2000; ++b) eng.renderIdle (bb, 512);
        check (idleBefore && pk > 0.01f && eng.getInstrument (ch)->isIdle(),
               "CPU: canal en reposo sin procesar, suena al tocar (" + String (pk, 3) + ") y vuelve al reposo tras la cola de reverb");
    }

    {
        // teclado por octava y pads dirigidos a una caja de ritmos del rack
        check (DrumMachine::drumForKey (48, 0) == DrumMachine::kick && DrumMachine::drumForKey (62, 0) == DrumMachine::snare
                   && DrumMachine::drumForKey (54, 0) == DrumMachine::openHat && DrumMachine::drumForKey (42, 1) == DrumMachine::closedHat,
               "Caja de ritmos: teclado por octava (Do = bombo en cualquier octava) y modo General MIDI");
        SequencerEngine eng;
        eng.prepare (sr, 512);
        eng.metronome = false;
        const int ch = eng.addInstrument (createNativeSynth ("dm909"));
        eng.padChannel = ch;
        AudioBuffer<float> bb (2, 512);
        eng.padInput (1, 110); // pad A02 = caja
        float pk = 0;
        for (int b = 0; b < 10; ++b) { eng.renderIdle (bb, 512); pk = jmax (pk, bb.getMagnitude (0, 512)); }
        eng.padInput (1, 0);
        check (pk > 0.05f && eng.getInstrument (ch)->getActiveVoices() > 0, "Pads de la MPC tocando la caja de ritmos 909 del rack");
    }

    {
        // presets propios: guardar, listar, cargar y borrar
        auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("syntri-presets-" + String::toHexString (Random::getSystemRandom().nextInt64()));
        ParamInstrument::presetRootOverride() = dir;
        CS01Synth a;
        a.set ("cutoff", 1234.0f);
        a.set ("wave", 2.0f);
        const auto nm = a.saveUserPreset ("Mi bajo gordo");
        CS01Synth b;
        bool listed = false;
        for (auto& p : b.allPresets()) listed = listed || p.name == nm;
        const bool loaded = b.applyPreset (nm) && std::abs (b.get ("cutoff") - 1234.0f) < 0.01f && (int) b.get ("wave") == 2;
        const bool deleted = b.deleteUserPreset (nm);
        bool gone = true;
        for (auto& p : b.allPresets()) gone = gone && p.name != nm;
        check (nm == "Mio: Mi bajo gordo" && listed && loaded && deleted && gone, "Presets propios: guardar, listar, cargar y borrar");
        ParamInstrument::presetRootOverride() = File();
        dir.deleteRecursively();
    }

    // ---- Mixer de la MPC (Hito 25): mute, solo, EQ por canal y mute de pads
    {
        auto runNote = [&] (SequencerEngine& eng, int ch, int note) {
            eng.selectedChannel = ch;
            AudioBuffer<float> bb (2, 512);
            eng.keyInput (note, 110);
            double e = 0;
            for (int b = 0; b < 16; ++b) { eng.renderIdle (bb, 512); e += bb.getRMSLevel (0, 0, 512); }
            eng.keyInput (note, 0);
            for (int b = 0; b < 200; ++b) eng.renderIdle (bb, 512);
            return e / 16.0;
        };
        SequencerEngine eng;
        eng.prepare (sr, 512);
        eng.metronome = false;
        const int a = eng.addInstrument (createNativeSynth ("cs01"));
        const int b2 = eng.addInstrument (createNativeSynth ("cs01"));
        const double base = runNote (eng, a, 36);
        eng.channelMute[(size_t) a] = true;
        const double muted = runNote (eng, a, 36);
        eng.channelMute[(size_t) a] = false;
        eng.channelSolo[(size_t) b2] = true;
        const double soloOther = runNote (eng, a, 36);
        eng.channelSolo[(size_t) b2] = false;
        eng.channelEq[(size_t) a].lowDb = -15.0f;
        const double cut = runNote (eng, a, 36);
        eng.channelEq[(size_t) a].lowDb = 0.0f;
        check (base > 0.01 && muted < base * 0.05 && soloOther < base * 0.05 && cut < base * 0.7,
               "Mixer: mute, solo de otro canal y EQ de graves (-15 dB) por canal (" + String (base, 3) + " / " + String (muted, 4) + " / " + String (soloOther, 4) + " / " + String (cut, 3) + ")");
        eng.getDrumSampler().padMute[0] = true;
        AudioBuffer<float> bb (2, 512);
        eng.padInput (0, 110);
        float pk = 0;
        for (int i = 0; i < 8; ++i) { eng.renderIdle (bb, 512); pk = jmax (pk, bb.getMagnitude (0, 512)); }
        eng.padInput (0, 0);
        check (pk < 1.0e-4f, "Mixer: pad A01 silenciado no suena");
        auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("syntri-mix-" + String::toHexString (Random::getSystemRandom().nextInt64()) + ".scbeat");
        eng.channelEq[(size_t) b2].midDb = 6.0f; eng.channelEq[(size_t) b2].midHz = 2500.0f; eng.channelSolo[(size_t) b2] = true;
        String err;
        BeatProject::save (eng, f, err);
        SequencerEngine e2;
        e2.prepare (sr, 512);
        AudioFormatManager fm;
        fm.registerBasicFormats();
        BeatProject::load (e2, f, fm, nullptr, err);
        check (std::abs (e2.channelEq[(size_t) b2].midDb.load() - 6.0f) < 1e-4f && std::abs (e2.channelEq[(size_t) b2].midHz.load() - 2500.0f) < 0.5f
                   && e2.channelSolo[(size_t) b2].load() && e2.getDrumSampler().padMute[0].load(),
               "Mixer: EQ, solo y mute de pads se guardan en el proyecto");
        f.deleteFile();
    }

    {
        // automatizacion grabada del fader NOTE VARIATION (carril "nvar" del canal de pads)
        SequencerEngine eng;
        eng.prepare (sr, 512);
        eng.metronome = false;
        eng.edit()[0].bars = 1;
        eng.ensureTracks();
        SeqAutomation a; a.channel = 0; a.param = "nvar"; a.points = { { 0, 0.9f } };
        eng.edit()[0].automation = { a };
        eng.commit();
        eng.start (0, false);
        AudioBuffer<float> bb (2, 512);
        for (int b = 0; b < 4; ++b) eng.renderBlock (bb, 512, 0);
        eng.stop();
        check (std::abs (eng.noteVar.load() - 0.9f) < 1e-4f && eng.noteVarTune() == 10, "Automatizacion del fader NOTE VARIATION (+10 st)");
    }

    {
        SequencerEngine eng;
        eng.prepare (sr, 512);
        const int a = eng.addInstrument (createNativeSynth ("cs01"));
        auto& v = eng.edit();
        v.push_back (Sequence());
        eng.ensureTracks();
        for (int k = 0; k < 4; ++k) { Note n; n.tick = k * 96; n.note = 50 + k; n.id = eng.nextNoteId(); v[0].tracks[(size_t) a].notes.push_back (n); }
        Note p; p.tick = 0; p.note = 36; p.id = eng.nextNoteId(); v[0].tracks[0].notes.push_back (p);
        const int copied = copyTracks (eng, 0, 1, { a }, false, true);
        check (copied == 4 && eng.getSequences()[1].tracks[(size_t) a].notes.size() == 4 && eng.getSequences()[1].tracks[0].notes.empty(),
               "Copiar solo la pista elegida a otro patron (" + String (copied) + " notas)");
    }

    // ---- Escalas, generador y biblioteca
    {
        check (snapToScale (61, 0, 1) == 60 && snapToScale (66, 0, 1) == 65 && snapToScale (70, 9, 2) == 69, "Correccion a escala (Do mayor, La menor)");
        MelodyParams mp;
        mp.root = 2; mp.scale = 6; mp.bars = 4;
        bool all = true;
        for (int st = 0; st < melodyStyles().size(); ++st)
        {
            mp.style = st;
            auto notes = generateMelody (mp);
            all = all && ! notes.empty();
            for (auto& n : notes) all = all && inScale (n.note, 2, 6) && n.tick >= 0 && n.tick < 4 * 384;
        }
        check (all, "Generador de melodias: " + String (melodyStyles().size()) + " estilos, todas las notas en la escala y dentro de los compases");
        bool libOk = patternLibrary().size() >= 10;
        for (auto& p : patternLibrary()) libOk = libOk && ! p.make (2).empty();
        check (libOk, "Biblioteca de patrones MIDI: " + String ((int) patternLibrary().size()) + " presets");
    }

    // ---- Proyecto .scbeat: guardar y abrir
    {
        SequencerEngine a;
        a.prepare (sr, 512);
        auto syn = std::make_unique<SubSynth>();
        auto pr = synthPresets()[2];
        syn->setParams (pr.p);
        syn->presetName = pr.name;
        a.addInstrument (std::move (syn));
        {
            auto fmi = createNativeSynth ("fm4");
            fmi->applyPreset ("DX Bajo solido (Solid Bass)");
            fmi->set ("l2", 77.0f);
            a.addInstrument (std::move (fmi));
        }
        a.setEngineModel (EngineModel::model3000);
        a.timingCorrect.swing = 62;
        a.ensureTracks();
        Note n; n.tick = 120; n.length = 30; n.note = 64; n.velocity = 77; n.id = a.nextNoteId();
        a.currentSequence().tracks[1].notes.push_back (n);
        Sequence s2; s2.name = "Coro"; s2.bars = 4; a.edit().push_back (s2);
        a.editSong().clips = { mkClip (0, 0, 0, 2, 1), mkClip (1, 2, 2, 4, 2) };
        a.editSong().clips[1].channel = 2; a.editSong().clips[1].start = 2 * 384 + 96; a.editSong().clips[1].offset = 48;
        a.editSong().trackNames[2] = "Bajo FM";
        a.editSong().trackVol[2] = 0.5f; a.editSong().trackSolo[2] = true; a.padColour[3] = 0xff112233; a.edit()[1].colour = 0xffa259ff;
        { SeqAutomation sa; sa.channel = 2; sa.param = "pan"; sa.points = { { 0, 0.25f }, { 768, 0.75f } }; a.editSong().automation = { sa }; }
        { auto gg = swingGroove ("Mi groove analizado", 61.0f, 16, 0); gg.factory = false; a.grooves.push_back (gg);
          a.channelGroove[2] = { (int) a.grooves.size() - 1, 0.8f, 0.3f }; a.editSong().clips[1].groove = -1; }
        auto pad = a.getDrumSampler().getPad (3);
        pad.tune = -3.0f; pad.muteGroup = 5;
        a.getDrumSampler().setPad (3, pad);
        a.setTempo (97.5);
        a.commit();
        auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("syntri-test-" + String::toHexString (Random::getSystemRandom().nextInt64()) + ".scbeat");
        String err;
        check (BeatProject::save (a, f, err), "Proyecto Crear: guardar " + err);
        SequencerEngine b;
        b.prepare (sr, 512);
        AudioFormatManager fm;
        fm.registerBasicFormats();
        check (BeatProject::load (b, f, fm, nullptr, err) && err.isEmpty(), "Proyecto Crear: abrir " + err);
        auto* bs = dynamic_cast<SubSynth*> (b.getInstrument (1));
        auto* bf = dynamic_cast<FMSynth*> (b.getInstrument (2));
        check (bf != nullptr && bf->presetName == "DX Bajo solido (Solid Bass)" && bf->get ("l2") == 77.0f && bf->get ("mono") == 1.0f,
               "Proyecto: canal FM con preajuste y parametros editados");
        check (b.getNumInstruments() == 3 && bs != nullptr && bs->presetName == pr.name && std::abs (bs->getParams().cutoff - pr.p.cutoff) < 0.01f,
               "Proyecto: canal de sinte con su preajuste");
        check (b.getSequences().size() == 2 && b.getSequences()[1].name == "Coro" && b.getSequences()[0].tracks.size() >= 2
                   && b.getSequences()[0].tracks[1].notes.size() == 1 && b.getSequences()[0].tracks[1].notes[0].tick == 120
                   && b.getSequences()[0].tracks[1].notes[0].velocity == 77, "Proyecto: secuencias y notas");
        check (b.getSong().clips.size() == 2 && b.getSong().clips[1].length == 4 * 384, "Proyecto: Playlist");
        check (b.getSong().clips[1].channel == 2 && b.getSong().clips[1].start == 2 * 384 + 96 && b.getSong().clips[1].offset == 48
                   && b.getSong().trackNames[2] == "Bajo FM" && b.getSong().automation.size() == 1 && b.getSong().automation[0].points.size() == 2,
               "Proyecto: bloques por canal, posicion fina, nombres de pista y automatizacion de la cancion");
        check (std::abs (b.getSong().trackVol[2] - 0.5f) < 1e-3f && b.getSong().trackSolo[2] && ! b.getSong().audible (1) && b.getSong().audible (2)
                   && b.padColour[3] == 0xff112233 && b.getSequences()[1].colour == 0xffa259ff, "Proyecto: volumen y solo de pista, color de pad y de patron");
        {
            // el volumen y el solo de la pista se oyen de verdad en modo cancion
            SequencerEngine q; q.prepare (sr, 512); q.ensureTracks(); q.metronome = false;
            for (int i = 0; i < 8; ++i) { Note z; z.tick = i * 96; z.note = 36; z.velocity = 120; z.id = q.nextNoteId(); q.currentSequence().tracks[0].notes.push_back (z); }
            q.editSong().clips = { mkClip (0, 0, 0, 2, 1) };
            q.songMode = true;
            auto level = [&] {
                q.commit(); q.start (0, false);
                AudioBuffer<float> x (2, 512); double e = 0;
                for (int i = 0; i < 150; ++i) { x.clear(); q.renderBlock (x, 512, 0); e += x.getRMSLevel (0, 0, 512); }
                q.stop();
                for (int i = 0; i < 150; ++i) q.renderIdle (x, 512);
                return e / 150;
            };
            const double full = level();
            q.editSong().trackVol[0] = 0.4f; const double low = level();
            q.editSong().trackVol[0] = 1.0f; q.editSong().trackSolo[1] = true; const double other = level();
            check (full > 1e-4 && low < full * 0.75 && low > full * 0.02 && other < full * 0.02, "Playlist: volumen y solo de pista (" + String (full, 4) + " / " + String (low, 4) + " / " + String (other, 5) + ")");
        }
        check (isPositiveAndBelow (b.channelGroove[2].groove, (int) b.grooves.size()) && b.grooves[(size_t) b.channelGroove[2].groove].name == "Mi groove analizado"
                   && std::abs (b.channelGroove[2].amount - 0.8f) < 1e-4f && b.getSong().clips[1].groove == -1
                   && std::abs (b.grooves[(size_t) b.channelGroove[2].groove].swingPercent() - 61.0f) < 0.01f,
               "Proyecto: grooves propios, groove por canal y por bloque");
        check (b.getDrumSampler().getPad (3).muteGroup == 5 && std::abs (b.getDrumSampler().getPad (3).tune + 3.0f) < 0.01f, "Proyecto: parametros de pad");
        check (b.getEngineSpec().model == EngineModel::model3000 && b.timingCorrect.swing == 62 && std::abs (b.getTempo() - 97.5) < 0.01, "Proyecto: motor, swing y tempo");
        f.deleteFile();
    }

    // ---- Mapa MPK mini
    {
        auto m = ControllerMap::mpkMini();
        auto e = m.map (MidiMessage::noteOn (10, 36, (uint8) 100), 0);
        check (e.type == MappedEvent::pad && e.index == 0 && e.value == 100, "MPK mini: pad 1 (nota 36, canal 10) -> A01");
        e = m.map (MidiMessage::noteOn (10, 44, (uint8) 80), 1);
        check (e.type == MappedEvent::pad && e.index == 24, "MPK mini: banco B del controlador en el banco B del secuenciador -> B09");
        e = m.map (MidiMessage::noteOn (1, 60, (uint8) 70), 0);
        check (e.type == MappedEvent::key && e.index == 60, "MPK mini: teclado en el canal 1");
        e = m.map (MidiMessage::controllerEvent (1, 74, 33), 0);
        check (e.type == MappedEvent::knob && e.index == 4 && e.value == 33, "MPK mini: K5 = CC 74");
        check (ControllerMap::fromString (m.toString()).toString() == m.toString(), "Mapa de controlador: guardar y cargar");
        e = m.map (MidiMessage::pitchWheel (1, 12000), 0);
        check (e.type == MappedEvent::bend && e.value == 12000, "MPK mini: joystick X = pitch bend");
        e = m.map (MidiMessage::controllerEvent (1, 64, 127), 0);
        check (e.type == MappedEvent::cc && e.index == 64, "MPK mini: pedal de sustain (CC64) en el canal del teclado");
        e = m.map (MidiMessage::controllerEvent (10, 1, 50), 0);
        check (e.type == MappedEvent::none, "MPK mini: CC fuera del canal del teclado se ignora");
        e = m.map (MidiMessage::controllerEvent (1, 118, 127), 0);
        check (e.type == MappedEvent::transport && e.index == tPlay, "MPK mini Plus: PLAY (CC118)");
        e = m.map (MidiMessage::controllerEvent (1, 119, 0), 0);
        check (e.type == MappedEvent::none, "MPK mini Plus: soltar REC no repite la accion");
        const uint8 mmcStop[] = { 0xF0, 0x7F, 0x7F, 0x06, 0x01, 0xF7 };
        e = m.map (MidiMessage (mmcStop, 6), 0);
        check (e.type == MappedEvent::transport && e.index == tStop, "MMC STOP");
        e = m.map (MidiMessage::programChange (10, 5), 0);
        check (e.type == MappedEvent::program && e.index == 5, "Pads en modo PROG CH -> cambio de preset");
        e = m.map (MidiMessage::controllerEvent (10, 18, 90), 1);
        check (e.type == MappedEvent::pad && e.index == 18 && e.value == 90, "Pads en modo CC (CC16+) -> pad del banco activo");
    }

    // ---- Clonador de loops de bateria
    {
        const double sr = 44100.0;
        const int len = (int) (sr * 2.0);   // 1 compas a 120 BPM
        AudioBuffer<float> loop (1, len);
        loop.clear();
        Random rng (7);
        auto addKick = [&] (int at) { for (int i = 0; i < (int) (sr * 0.35) && at + i < len; ++i) { const float t = i / (float) sr; loop.addSample (0, at + i, 0.9f * std::exp (-t * 9.0f) * std::sin (MathConstants<float>::twoPi * (50.0f + 90.0f * std::exp (-t * 30.0f)) * t)); } };
        auto addSnare = [&] (int at) {
            IIRFilter hp; hp.setCoefficients (IIRCoefficients::makeHighPass (sr, 1500.0));
            for (int i = 0; i < (int) (sr * 0.2) && at + i < len; ++i) { const float t = i / (float) sr;
                loop.addSample (0, at + i, 0.6f * std::exp (-t * 18.0f) * (0.5f * std::sin (MathConstants<float>::twoPi * 190.0f * t) + hp.processSingleSampleRaw (rng.nextFloat() * 2.0f - 1.0f))); } };
        auto addHat = [&] (int at, float decay) {
            IIRFilter hp; hp.setCoefficients (IIRCoefficients::makeHighPass (sr, 7000.0));
            for (int i = 0; i < (int) (sr * 0.4) && at + i < len; ++i) { const float t = i / (float) sr;
                loop.addSample (0, at + i, 0.35f * std::exp (-t * decay) * hp.processSingleSampleRaw (rng.nextFloat() * 2.0f - 1.0f)); } };
        const int beat = (int) (sr * 0.5);
        addKick (0); addKick (2 * beat + beat / 2);
        addSnare (beat); addSnare (3 * beat);
        addHat (beat / 2, 60.0f); addHat (3 * beat / 2, 60.0f); addHat (5 * beat / 2 + beat / 4, 60.0f); addHat (7 * beat / 2, 8.0f);
        CloneSettings cs;
        cs.bars = guessLoopBars (len, sr);
        cs.layeredHats = false;
        auto hits = cloneDrumLoop (loop, sr, cs);
        int kicks = 0, snares = 0, ch = 0, oh = 0;
        String desc;
        for (auto& h : hits)
        {
            kicks += h.role == CloneRole::kick; snares += h.role == CloneRole::snare || h.role == CloneRole::clap;
            ch += h.role == CloneRole::closedHat; oh += h.role == CloneRole::openHat || h.role == CloneRole::cymbal;
            desc << cloneRoleNames()[(int) h.role] << "@" << (int) h.tick << " ";
        }
        check (cs.bars == 1 && std::abs (cloneLoopBpm (len, sr, cs.bars) - 120.0) < 0.1, "Clonador: tempo del loop (120 BPM, 1 compas)");
        check (kicks == 2 && snares == 2 && ch == 3 && oh == 1, "Clonador: clasifica bombo/caja/charles: " + desc);
        bool timing = true;
        for (auto& h : hits)
            if (h.role == CloneRole::kick && ! (std::abs ((int) h.tick - 0) <= 2 || std::abs ((int) h.tick - 240) <= 2)) timing = false;
        check (timing, "Clonador: conserva el tiempo exacto (bombo en 0 y en 2.2)");
    }

    // ---- Clonador: tempo real del loop (silencio inicial, cola y tempo que no es 120)
    {
        const double sr = 44100.0;
        for (double bpmTrue : { 93.0, 140.0, 76.0 })
        {
            const double beatS = 60.0 / bpmTrue;
            const int lead = (int) (sr * 0.137), bars = 2;
            const int body = (int) std::round (bars * 4 * beatS * sr);
            for (int withTail : { 0, 1 })
            {
                const int len = lead + body + (withTail ? (int) (sr * 0.6) : 0);
                AudioBuffer<float> loop (1, len);
                loop.clear();
                Random rng (3);
                auto hit = [&] (double beatPos, float f0, float dec, bool noise) {
                    const int at = lead + (int) std::round (beatPos * beatS * sr);
                    for (int i = 0; i < (int) (sr * 0.25) && at + i < len; ++i)
                    {
                        const float t = i / (float) sr;
                        const float x = noise ? rng.nextFloat() * 2 - 1 : std::sin (MathConstants<float>::twoPi * f0 * t);
                        loop.addSample (0, at + i, 0.7f * std::exp (-t * dec) * x);
                    }
                };
                // patron con sincopas: bombo 0, 1.75, 2.5; caja 1, 3; charles en corcheas
                for (int b = 0; b < bars; ++b)
                {
                    for (double kp : { 0.0, 1.75, 2.5 }) hit (b * 4 + kp, 60.0f, 12.0f, false);
                    for (double sp : { 1.0, 3.0 }) hit (b * 4 + sp, 200.0f, 20.0f, true);
                    for (int e = 0; e < 8; ++e) hit (b * 4 + e * 0.5 + 0.0001, 0, 60.0f, true);
                }
                const auto lt = analyseLoopTempo (loop, sr);
                CloneSettings cs;
                cs.bars = lt.bars; cs.bpm = lt.bpm; cs.startSample = lt.startSample; cs.layeredHats = false;
                auto hits = cloneDrumLoop (loop, sr, cs);
                bool kickOk = false;
                for (auto& h : hits) if (std::abs ((int) h.tick - (int) (1.75 * PPQ)) <= 3) kickOk = true;
                check (std::abs (lt.bpm - bpmTrue) < 0.6 && lt.bars == bars && std::abs (lt.startSample - lead) < (int) (sr * 0.004) && kickOk,
                       "Clonador: detecta " + String (bpmTrue, 0) + " BPM" + (withTail ? " con cola" : "") + " (" + String (lt.bpm, 2) + " BPM, "
                           + String (lt.bars) + " comp., inicio " + String (lt.startSample) + "/" + String (lead) + ", bombo 1.75 " + (kickOk ? "ok" : "MAL") + ")");
            }
        }
    }

    // ---- Escaner de expansiones MPC en todos los discos (carpetas, Expansion.xml, .xpm sueltos, paquetes .xpn)
    {
        auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("xs_exp_test");
        tmp.deleteRecursively();
        auto expDir = tmp.getChildFile ("Disco/Musica/Expansions/MiExp");
        expDir.getChildFile ("Programs").createDirectory();
        expDir.getChildFile ("Expansion.xml").replaceWithText ("<expansion><title>Mi Expansion</title></expansion>");
        expDir.getChildFile ("Programs/Kit Trap.xpm").replaceWithText ("<MPCVObject/>");
        auto loose = tmp.getChildFile ("Otro/Cosas/Sueltos");
        loose.createDirectory();
        loose.getChildFile ("Suelto.xpm").replaceWithText ("<MPCVObject/>");
        auto pk = tmp.getChildFile ("Descargas");
        pk.createDirectory();
        {
            ZipFile::Builder zb;
            auto src = tmp.getChildFile ("zipsrc/Pack/Kit.xpm");
            src.getParentDirectory().createDirectory();
            src.replaceWithText ("<MPCVObject/>");
            zb.addFile (src, 5, "Pack/Kit.xpm");
            FileOutputStream os (pk.getChildFile ("Pack.xpn"));
            zb.writeToStream (os, nullptr);
        }
        tmp.getChildFile ("zipsrc").deleteRecursively();
        const auto roots = discoverExpansionRoots (nullptr, nullptr, { tmp }, 6);
        bool hasExp = false, hasLoose = false, hasPk = false;
        for (auto& r : roots) { hasExp |= r == tmp.getChildFile ("Disco/Musica/Expansions"); hasLoose |= r == loose; hasPk |= r == pk; }
        const auto name = expansionNameFor (expDir.getChildFile ("Programs/Kit Trap.xpm"));
        check (hasExp && hasLoose && hasPk && name == "Mi Expansion",
               "Expansiones MPC: busqueda en disco encuentra Expansions, .xpm sueltos y .xpn (" + String (roots.size()) + " carpetas, nombre '" + name + "')");
        File installed;
        String err;
        const bool inst = installXpn (pk.getChildFile ("Pack.xpn"), installed, err);
        check (inst && installed.getChildFile ("Pack/Kit.xpm").existsAsFile(), "Expansiones MPC: instala un paquete .xpn " + err);
        installed.deleteRecursively();
        tmp.deleteRecursively();
    }

    // ---- Importar kits (xpm de MPC, carpetas, kits clasicos)
    {
        check (roleFromName ("Kick_Hard_01") == 0 && roleFromName ("SNR tight") == 1 && roleFromName ("Open Hat 2") == 3 && roleFromName ("hh_closed") == 2
               && roleFromName ("Clap 909") == 4 && roleFromName ("808 Bass C") == 14, "Kits: papeles por nombre de archivo");
        auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("kit_" + String (Random::getSystemRandom().nextInt()));
        dir.createDirectory();
        AudioBuffer<float> b (1, 2000);
        for (int i = 0; i < 2000; ++i) b.setSample (0, i, 0.4f * std::sin (i * 0.05f));
        auto writeWav = [&b] (const File& f) {
            f.deleteFile();
            WavAudioFormat w;
            std::unique_ptr<OutputStream> os (f.createOutputStream());
            std::unique_ptr<AudioFormatWriter> wr (w.createWriterFor (os.get(), 44100.0, 1, 16, {}, 0));
            if (wr) { os.release(); wr->writeFromAudioSampleBuffer (b, 0, 2000); }
        };
        for (auto n : { "MyKick", "MySnare", "Hat Closed", "Rim Shot" }) writeWav (dir.getChildFile (String (n) + ".wav"));
        dir.getChildFile ("Kit.xpm").replaceWithText ("<?xml version=\"1.0\"?><MPCVObject><Program type=\"Drum\"><Instruments>"
            "<Instrument number=\"1\"><MuteGroup>0</MuteGroup><Layers><Layer number=\"1\"><SampleName>MyKick</SampleName><Volume>0.8</Volume><Pan>0.5</Pan></Layer></Layers></Instrument>"
            "<Instrument number=\"2\"><MuteGroup>3</MuteGroup><OneShot>False</OneShot><Layers><Layer number=\"1\"><SampleName>MySnare</SampleName></Layer></Layers></Instrument>"
            "<Instrument number=\"3\"><Layers><Layer number=\"1\"><SampleName>Missing</SampleName></Layer></Layers></Instrument>"
            "</Instruments></Program></MPCVObject>");
        AudioFormatManager fm;
        fm.registerBasicFormats();
        SequencerEngine e;
        e.prepare (44100.0, 512);
        auto r = importMpcProgram (e, dir.getChildFile ("Kit.xpm"), fm, 16);
        const auto p1 = e.getDrumSampler().getPad (16), p2 = e.getDrumSampler().getPad (17);
        check (r.loaded == 2 && r.missing.size() == 1 && p1.name == "MyKick" && std::abs (p1.level - 0.8f) < 0.01f && p2.muteGroup == 3 && ! p2.oneShot,
               "Kits: importar programa .xpm de MPC (pads, nivel, choke, note on)");
        auto r2 = importFolderKit (e, dir, fm, 32);
        check (r2.loaded == 4 && e.getDrumSampler().getPad (32).name == "MyKick" && e.getDrumSampler().getPad (33).name == "MySnare"
               && e.getDrumSampler().getPad (34).name == "Hat Closed" && e.getDrumSampler().getPad (37).name == "Rim Shot",
               "Kits: carpeta con mapeo automatico (bombo A01, caja A02, charles A03, aro A06)");
        loadClassicKit (e, 0, 48);
        check (e.getDrumSampler().getPad (48).original != nullptr && e.getDrumSampler().getPad (48).bits == 8, "Kits clasicos (estilo LinnDrum 8 bits)");
        dir.deleteRecursively();
    }

    // ---- Efectos por canal y en la salida maestra
    {
        struct Half : public syntri::TrackInsertProcessor
        {
            void prepare (double, int) override {}
            void process (AudioBuffer<float>& b, int n) override { for (int c = 0; c < b.getNumChannels(); ++c) b.applyGain (c, 0, n, 0.5f); }
            bool isEmpty() const override { return false; }
        } half, half2;
        auto peakOf = [] (SequencerEngine& e) {
            AudioBuffer<float> out (2, 512);
            float pk = 0;
            e.start (0, false);
            for (int k = 0; k < 20; ++k) { out.clear(); e.renderBlock (out, 512, 0); pk = jmax (pk, out.getMagnitude (0, 512)); }
            e.stop();
            return pk;
        };
        SequencerEngine eng;
        eng.prepare (44100.0, 512);
        eng.setEngineModel (EngineModel::modern);   // sin color de maquina: la medida es lineal
        eng.metronome = false;
        eng.ensureTracks();
        Note n; n.tick = 0; n.length = 96; n.note = 36; n.velocity = 127; n.id = eng.nextNoteId();
        eng.edit()[0].tracks[0].notes.push_back (n);
        eng.commit();
        const float base = peakOf (eng);
        eng.channelFx[0] = &half;
        const float withFx = peakOf (eng);
        eng.masterFx = &half2;
        const float withMaster = peakOf (eng);
        eng.channelFx[0] = nullptr;
        eng.masterFx = nullptr;
        check (base > 0.05f && withFx < base * 0.62f && withFx > base * 0.38f && withMaster < withFx * 0.62f,
               "Efectos por canal y maestro se aplican (" + String (base, 3) + " -> " + String (withFx, 3) + " -> " + String (withMaster, 3) + ")");
        eng.fxText[0] = "rack-pads"; eng.fxText[64] = "rack-master";
        auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("fx_" + String (Random::getSystemRandom().nextInt()) + ".scbeat");
        String err;
        BeatProject::save (eng, f, err);
        SequencerEngine e2;
        e2.prepare (44100.0, 512);
        AudioFormatManager fm;
        BeatProject::load (e2, f, fm, nullptr, err);
        check (e2.fxText[0] == "rack-pads" && e2.fxText[64] == "rack-master", "Efectos por canal se guardan con el proyecto");
        f.getSiblingFile (f.getFileNameWithoutExtension() + " - muestras").deleteRecursively();
        f.deleteFile();
    }

    // ---- Programas de la MPC (kits propios) y efectos por pad
    if (SystemStats::getEnvironmentVariable ("XSTUDIO_KITS", {}).isNotEmpty())      // los kits del usuario como programas de Crear
        for (const auto& f : BeatProject::kitLibraryPrograms())
        {
            SequencerEngine e; e.prepare (44100.0, 512); AudioFormatManager fm; fm.registerBasicFormats(); String err; const bool ok = BeatProject::loadProgram (e, f, fm, err); int n = 0; for (int i = 0; i < 64; ++i) { const auto q = e.getDrumSampler().getPad (i); n += q.original != nullptr && q.original->getMagnitude (0, q.original->getNumSamples()) > 0.1f; }
            check (ok && err.isEmpty() && n == 32, "Kit en Crear: " + f.getFileNameWithoutExtension() + " " + String (n) + " pads " + err);
        }
    {
        const double sr = 44100.0;
        SequencerEngine eng;
        eng.prepare (sr, 512);
        AudioBuffer<float> tone (1, 8820);
        for (int i = 0; i < tone.getNumSamples(); ++i) tone.setSample (0, i, 0.5f * std::sin (MathConstants<float>::twoPi * 440.0f * i / 44100.0f));
        auto& smp = eng.getDrumSampler();
        smp.setPadSample (20, tone, sr, "tono");
        auto p = smp.getPad (20);
        p.tune = 3; p.oneShot = false; p.muteGroup = 4; p.poly = false; p.sampleRateHz = 12000; p.bits = 8; p.reverse = true; p.reverbSend = 0.3f; p.level = 0.7f;
        smp.setPad (20, p);
        smp.reverbSize = 0.8f;
        auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("prog_" + String (Random::getSystemRandom().nextInt()) + ".xsprog");
        String err;
        const bool saved = BeatProject::saveProgram (eng, f, err);
        SequencerEngine e2;
        e2.prepare (sr, 512);
        AudioFormatManager fm;
        fm.registerBasicFormats();
        const bool loaded = BeatProject::loadProgram (e2, f, fm, err);
        const auto q = e2.getDrumSampler().getPad (20);
        check (saved && loaded && q.original != nullptr && q.original->getNumSamples() == 8820 && std::abs (q.tune - 3) < 0.01f && ! q.oneShot
               && q.muteGroup == 4 && ! q.poly && std::abs (q.sampleRateHz - 12000) < 1 && q.bits == 8 && q.reverse && std::abs (q.reverbSend - 0.3f) < 0.01f
               && std::abs (e2.getDrumSampler().reverbSize.load() - 0.8f) < 0.01f && e2.getDrumSampler().getPad (0).original != nullptr,
               "Programa MPC: guarda y carga muestras y ajustes por pad (pitch, note on, choke, mono, sample rate, bits, reverse, reverb) " + err);
        f.getSiblingFile (f.getFileNameWithoutExtension() + " - muestras").deleteRecursively();
        f.deleteFile();
        // el pad suena con sus efectos y la reverb deja cola
        AudioBuffer<float> out (2, 512);
        e2.getDrumSampler().prepare (sr, 512);
        e2.getDrumSampler().noteOn (PadSampler::baseNote + 20, 120);
        float peak = 0;
        bool finite = true;
        for (int k = 0; k < 30; ++k) { out.clear(); e2.getDrumSampler().render (out, 0, 512); peak = jmax (peak, out.getMagnitude (0, 0, 512)); for (int i = 0; i < 512; ++i) finite = finite && std::isfinite (out.getSample (0, i)); }
        e2.getDrumSampler().noteOff (PadSampler::baseNote + 20);
        check (peak > 0.05f && finite, "Pad con reverse, 12 kHz, 8 bits y reverb suena");
        // TRUNCATE
        auto t = chop::truncate (tone, 1000, 5000, sr, 2.0f);
        check (t.getNumSamples() == 4000 && std::abs (t.getSample (0, 0)) < 1e-4f && std::abs (t.getSample (0, 3999)) < 0.01f, "TRUNCATE recorta con fundidos");
    }

    // ---- FM-6 (6 operadores)
    {
        FM6Synth fm;
        fm.prepare (44100.0, 512);
        bool algOk = true;
        for (int a = 0; a < 32; ++a)
        {
            const auto& al = fm6Algorithm (a);
            algOk = algOk && ! al.carriers.empty();
            for (auto& [src, dst] : al.edges) algOk = algOk && src > dst; // los moduladores se calculan antes
        }
        check (algOk, "FM-6: 32 algoritmos validos");
        const auto presets = fm.getPresets();
        int cats = 0;
        StringArray seen;
        for (auto& p : presets) { const auto c = FM6Synth::categoryOf (p.name); if (! seen.contains (c)) { seen.add (c); ++cats; } }
        bool allSound = true, finite = true;
        String quiet;
        for (auto& p : presets)
        {
            fm.allNotesOff();
            fm.applyPreset (p.name);
            AudioBuffer<float> b (2, 512);
            float peak = 0;
            fm.noteOn (60, 110);
            for (int k = 0; k < 40; ++k)
            {
                b.clear();
                fm.render (b, 0, 512);
                peak = jmax (peak, b.getMagnitude (0, 0, 512));
                for (int i = 0; i < 512; ++i) finite = finite && std::isfinite (b.getSample (0, i));
            }
            fm.noteOff (60);
            if (peak < 0.01f || peak > 2.0f) { allSound = false; quiet << p.name << " (" << String (peak, 3) << ") "; }
        }
        check (presets.size() >= 30 && cats >= 9, "FM-6: " + String ((int) presets.size()) + " presets en " + String (cats) + " categorias");
        check (allSound && finite, "FM-6: todos los presets suenan con nivel sano " + quiet);
        fm.allNotesOff();
        fm.applyPreset ("PIANO - Piano electrico de puas");
        fm.noteOn (60, 100);
        AudioBuffer<float> b (2, 512);
        for (int k = 0; k < 400 && fm.getActiveVoices() > 0; ++k) { b.clear(); fm.render (b, 0, 512); if (k == 2) fm.noteOff (60); }
        check (fm.getActiveVoices() == 0, "FM-6: las voces terminan tras soltar la nota");
    }

    // ---- OB-8 (estilo Oberheim)
    {
        OB8Synth ob;
        ob.prepare (44100.0, 512);
        const auto presets = ob.getPresets();
        bool allSound = true, finite = true;
        String bad;
        for (auto& p : presets)
        {
            ob.allNotesOff();
            ob.applyPreset (p.name);
            AudioBuffer<float> b (2, 512);
            float peak = 0;
            ob.noteOn (48, 110); ob.noteOn (55, 100); ob.noteOn (64, 100);
            for (int k = 0; k < 60; ++k)
            {
                b.clear(); ob.render (b, 0, 512);
                peak = jmax (peak, b.getMagnitude (0, 0, 512), b.getMagnitude (1, 0, 512));
                for (int i = 0; i < 512; ++i) finite = finite && std::isfinite (b.getSample (0, i)) && std::isfinite (b.getSample (1, i));
            }
            if (peak < 0.01f || peak > 2.5f) { allSound = false; bad << p.name << " (" << String (peak, 3) << ") "; }
        }
        check (presets.size() >= 15 && allSound && finite, "OB-8: " + String ((int) presets.size()) + " presets suenan con nivel sano " + bad);
        // voces: modo simple = 1 voz por nota, unisono = 8
        ob.allNotesOff(); ob.applyPreset ("Init");
        AudioBuffer<float> b (2, 512);
        ob.noteOn (60, 100); ob.noteOn (64, 100); b.clear(); ob.render (b, 0, 512);
        const int simple = ob.getActiveVoices();
        ob.allNotesOff(); ob.set ("mode", 2); ob.noteOn (60, 100); b.clear(); ob.render (b, 0, 512);
        const int uni = ob.getActiveVoices();
        ob.allNotesOff(); ob.set ("mode", 1); ob.noteOn (60, 100); b.clear(); ob.render (b, 0, 512);
        const int dbl = ob.getActiveVoices();
        check (simple == 2 && uni == 8 && dbl == 2, "OB-8: modos simple/unisono/doble (" + String (simple) + "/" + String (uni) + "/" + String (dbl) + ")");
        // filtro de 4 polos mas pronunciado que el de 2 polos
        auto hfRatio = [&] (int poles) {
            ob.allNotesOff(); ob.applyPreset ("Init");
            ob.set ("poles", (float) poles); ob.set ("cutoff", 500); ob.set ("reso", 0); ob.set ("fenv", 0); ob.set ("ktrack", 0); ob.set ("drift", 0); ob.set ("lvl2", 0);
            ob.noteOn (45, 127);
            double total = 0, diff = 0;
            for (int k = 0; k < 20; ++k)
            {
                b.clear(); ob.render (b, 0, 512);
                if (k < 4) continue;
                for (int i = 1; i < 512; ++i) { const float x = b.getSample (0, i); total += x * x; const float d = x - b.getSample (0, i - 1); diff += d * d; }
            }
            return diff / jmax (1.0e-12, total);
        };
        const double r2 = hfRatio (0), r4 = hfRatio (1);
        check (r4 < r2 * 0.7, "OB-8: el filtro de 4 polos corta mas agudos que el de 2 (" + String (r4, 5) + " < " + String (r2, 5) + ")");
        ob.allNotesOff(); ob.applyPreset ("POLY - Acordes OB (estilo 80s)");
        ob.noteOn (60, 100);
        for (int k = 0; k < 600 && (k < 3 || ob.getActiveVoices() > 0); ++k) { b.clear(); ob.render (b, 0, 512); if (k == 2) ob.noteOff (60); }
        check (ob.getActiveVoices() == 0, "OB-8: las voces terminan tras soltar la nota");
    }

    // ---- SFX Box
    {
        SFXSynth fx;
        fx.prepare (44100.0, 512);
        const auto& list = sfxRecipes();
        bool allOk = true;
        String bad;
        for (int r = 0; r < (int) list.size(); ++r)
        {
            fx.allNotesOff();
            fx.noteOn (SFXSynth::baseNote + r, 110);
            AudioBuffer<float> b (2, 512);
            float peak = 0;
            bool finite = true;
            int blocks = 0;
            for (; blocks < 600 && fx.getActiveVoices() > 0; ++blocks)
            {
                b.clear(); fx.render (b, 0, 512);
                peak = jmax (peak, b.getMagnitude (0, 0, 512));
                for (int i = 0; i < 512; ++i) finite = finite && std::isfinite (b.getSample (0, i));
            }
            if (peak < 0.05f || ! finite || blocks >= 600) { allOk = false; bad << list[(size_t) r].name << " (" << String (peak, 3) << ", " << blocks << ") "; }
        }
        check (list.size() >= 45 && allOk, "SFX Box: " + String ((int) list.size()) + " efectos suenan y terminan solos " + bad);
        check (fx.recipeForNote (SFXSynth::baseNote) == 0 && fx.recipeForNote (SFXSynth::baseNote + 5) == 5, "SFX Box: modo kit, un efecto por tecla");
        // modo melodico: el mismo efecto una octava arriba sube el tono (cuenta de cruces por cero)
        auto crossings = [&] (int note) {
            fx.allNotesOff(); fx.applyPreset ("Kit completo");
            fx.set ("mode", 1); fx.set ("sound", 33.0f);   // pitido de censura (seno)
            fx.noteOn (note, 127);
            AudioBuffer<float> b (2, 4096);
            b.clear(); fx.render (b, 0, 4096);
            int c = 0;
            for (int i = 1001; i < 4096; ++i) if ((b.getSample (0, i - 1) < 0) != (b.getSample (0, i) < 0)) ++c;
            return c;
        };
        const int c60 = crossings (60), c72 = crossings (72);
        check (list[33].name == "Pitido de censura" && c72 > c60 * 1.8 && c72 < c60 * 2.2, "SFX Box: modo melodico transpone (" + String (c60) + " -> " + String (c72) + ")");
    }

    // ---- Kits latinos
    {
        const auto names = latinKitNames();
        bool ok = names.size() >= 14;
        String bad;
        for (int k = 0; k < names.size(); ++k)
            for (int i = 0; i < 16; ++i)
            {
                auto b = renderLatinSound (k, i, 44100.0);
                const float pk = b.getMagnitude (0, b.getNumSamples());
                bool fin = true;
                for (int j = 0; j < b.getNumSamples(); ++j) fin = fin && std::isfinite (b.getSample (0, j));
                if (pk < 0.3f || pk > 1.0f || ! fin || b.getNumSamples() < 1000) { ok = false; bad << names[k] << "/" << latinSoundNames (k)[i] << " "; }
            }
        SequencerEngine le;
        le.prepare (44100.0, 512);
        loadLatinKit (le, 0, 16);
        const auto p = le.getDrumSampler().getPad (16);
        check (ok && p.hasSound() && p.name == latinSoundNames (0)[0], "Kits latinos: " + String (names.size()) + " kits x 16 sonidos sintetizados " + bad);
    }

    // ---- LX-8 Latin Workstation (wavetable)
    {
        LatinWavetable lx;
        lx.prepare (44100.0, 512);
        bool ok = true;
        String bad;
        const auto presets = lx.getPresets();
        for (auto& p : presets)
        {
            lx.allNotesOff();
            lx.applyPreset (p.name);
            AudioBuffer<float> b (2, 512);
            float peak = 0;
            bool fin = true;
            lx.noteOn (48, 110); lx.noteOn (60, 100); lx.noteOn (64, 100);
            for (int k = 0; k < 40; ++k)
            {
                b.clear(); lx.render (b, 0, 512);
                peak = jmax (peak, b.getMagnitude (0, 0, 512), b.getMagnitude (1, 0, 512));
                for (int i = 0; i < 512; ++i) fin = fin && std::isfinite (b.getSample (0, i));
            }
            if (peak < 0.01f || peak > 3.0f || ! fin) { ok = false; bad << p.name << " (" << String (peak, 3) << ") "; }
        }
        // tablas sin aliasing: la tabla de nivel alto solo tiene armonicos bajos (mas suave que la de nivel 0)
        const float* t0 = LatinWavetable::frameData (0, 10, 0);
        const float* t8 = LatinWavetable::frameData (0, 10, 8);
        double d0 = 0, d8 = 0;
        for (int i = 1; i < LatinWavetable::tableSize; ++i) { d0 += std::abs (t0[i] - t0[i - 1]); d8 += std::abs (t8[i] - t8[i - 1]); }
        check (presets.size() >= 30 && ok && d8 < d0, "LX-8: " + String ((int) presets.size()) + " presets suenan y las tablas estan limitadas en banda " + bad);
    }


    // ---- TRUENO DS-4 (estilo Perkons HD-01)
    {
        ThunderDrum td;
        td.prepare (44100.0, 512);
        // cada voz x algoritmo x modo suena y es finito
        bool ok = true;
        String bad;
        for (int v = 0; v < 4; ++v)
            for (int a = 0; a < 3; ++a)
                for (int m = 0; m < 3; ++m)
                {
                    td.allNotesOff();
                    td.set (ThunderDrum::paramId (v, ThunderDrum::algo), (float) a);
                    td.set (ThunderDrum::paramId (v, ThunderDrum::mode), (float) m);
                    td.set (ThunderDrum::paramId (v, ThunderDrum::vcf), 2.0f);
                    td.set (ThunderDrum::paramId (v, ThunderDrum::cutoff), 1.0f);
                    td.set (ThunderDrum::paramId (v, ThunderDrum::level), 0.9f);
                    td.set (ThunderDrum::paramId (v, ThunderDrum::decay), 0.4f);
                    td.noteOn (36 + v, 120);
                    AudioBuffer<float> b (2, 512);
                    float peak = 0; bool fin = true;
                    for (int k = 0; k < 20; ++k)
                    {
                        b.clear(); td.render (b, 0, 512);
                        peak = jmax (peak, b.getMagnitude (0, 0, 512));
                        for (int i = 0; i < 512; ++i) fin = fin && std::isfinite (b.getSample (0, i));
                    }
                    if (peak < 0.005f || ! fin) { ok = false; bad << "v" << v + 1 << "a" << a + 1 << "m" << m + 1 << "(" << String (peak, 4) << ") "; }
                }
        check (ok, "TRUENO DS-4: las 4 voces x 3 algoritmos x 3 modos suenan " + bad);

        // secuenciador: x2 en la voz 1 = el doble de disparos; ratchet x3; odds 1/2
        ThunderDrum sq;
        sq.prepare (44100.0, 512);
        sq.setTempo (120.0);
        ThunderDrum::Pattern p;
        for (int s = 0; s < 16; s += 4) p.tracks[0].steps[(size_t) s].on = true;   // 4 por compas
        p.tracks[1] = p.tracks[0]; p.tracks[1].rate = 5;                           // x2
        p.tracks[2].steps[0].on = true; p.tracks[2].steps[0].ratchet = 3;          // 1 paso, ratchet x3
        p.tracks[3].steps[0].on = true; p.tracks[3].steps[0].odds = 1;            // 1/2: cada 2 pasadas
        sq.setPattern (p);
        sq.setStandalonePlay (true);
        std::array<int, 4> trig {};
        std::array<float, 4> prevMeter {};
        // contamos disparos via getActiveVoices no es fiable; usamos el contador interno a traves de la medicion por bloques cortos
        const int blocks = (int) (44100.0 * 8.0 / 64);   // 4 compases a 120 BPM = 8 s
        AudioBuffer<float> b (2, 64);
        std::array<int, 4> lastStep { -1, -1, -1, -1 };
        int stepChanges0 = 0, stepChanges1 = 0;
        for (int k = 0; k < blocks; ++k)
        {
            b.clear(); sq.render (b, 0, 64);
            for (int v = 0; v < 2; ++v)
            {
                const int cs = sq.currentStep (v);
                if (cs != lastStep[(size_t) v]) { (v == 0 ? stepChanges0 : stepChanges1)++; lastStep[(size_t) v] = cs; }
            }
        }
        (void) trig; (void) prevMeter;
        check (std::abs (stepChanges0 - 64) <= 1 && std::abs (stepChanges1 - 128) <= 2,
               "TRUENO DS-4: x1 = 64 pasos y x2 = 128 pasos en 4 compases (" + String (stepChanges0) + ", " + String (stepChanges1) + ")");

        // estado extra (patron, locks, kits) ida y vuelta
        ThunderDrum a;
        auto pa = a.getPattern();
        pa.tracks[2].steps[5].on = true; pa.tracks[2].steps[5].accent = true; pa.tracks[2].steps[5].ratchet = 4;
        pa.tracks[2].steps[5].lock[ThunderDrum::tune] = 0.75f; pa.tracks[1].rate = 7; pa.tracks[3].shuffle = 9; pa.tracks[0].modDepth[3] = 0.5f;
        a.setPattern (pa);
        a.savePatternSlot (12);
        a.set ("volume", 0.33f);
        a.saveKitSlot (40);
        ThunderDrum c2;
        c2.setExtraState (a.getExtraState());
        const auto pc = c2.getPattern();
        const auto& st = pc.tracks[2].steps[5];
        const bool okLoad = c2.loadKitSlot (40) && std::abs (c2.get ("volume") - 0.33f) < 1e-3f;
        check (st.on && st.accent && st.ratchet == 4 && std::abs (st.lock[ThunderDrum::tune] - 0.75f) < 1e-3f && std::isnan (st.lock[ThunderDrum::decay])
               && pc.tracks[1].rate == 7 && pc.tracks[3].shuffle == 9 && std::abs (pc.tracks[0].modDepth[3] - 0.5f) < 0.01f
               && c2.patternSlotUsed (12) && okLoad && c2.getPresets().size() >= 6,
               "TRUENO DS-4: patrones, locks, kits y presets se guardan y se recuperan");
    }

    // ---- Resintesis de loops completos
    {
        // loop sintetico de 2 compases a 100 BPM: bombo en negras, bajo (La1 / Do2), acordes (Do mayor) y melodia
        const double r = 44100.0;
        const int len = (int) (r * 60.0 / 100.0 * 8);
        AudioBuffer<float> lp (2, len);
        lp.clear();
        const int beat = len / 8;
        auto addTone = [&] (int midi, int from, int dur, float amp, int harmonics) {
            const double f = 440.0 * std::pow (2.0, (midi - 69) / 12.0);
            for (int i = 0; i < dur && from + i < len; ++i)
            {
                const float env = jmin (1.0f, i / 200.0f) * jmin (1.0f, (dur - i) / 400.0f);
                float v = 0;
                for (int h = 1; h <= harmonics; ++h) v += (float) std::sin (MathConstants<double>::twoPi * f * h * i / r) / h;
                for (int c = 0; c < 2; ++c) lp.addSample (c, from + i, v * amp * env);
            }
        };
        Random rnd (3);
        for (int b = 0; b < 8; ++b)
            for (int i = 0; i < (int) (0.15 * r); ++i)
            {
                const float v = (float) std::sin (MathConstants<double>::twoPi * (50.0 + 100.0 * std::exp (-i / 800.0)) * i / r) * std::exp (-i / (0.05f * (float) r)) * 0.6f
                              + (rnd.nextFloat() - 0.5f) * std::exp (-i / 200.0f) * 0.4f;
                for (int c = 0; c < 2; ++c) lp.addSample (c, b * beat + i, v);
            }
        for (int b = 0; b < 8; ++b) addTone (b % 4 < 2 ? 45 : 48, b * beat, beat - 400, 0.35f, 3);          // bajo
        for (int b = 0; b < 8; b += 2) for (int m : { 60, 64, 67 }) addTone (m, b * beat, beat * 2 - 600, 0.12f, 6);   // acordes
        ResynthSettings st;
        st.bars = 2;
        const auto res = resynthAnalyse (lp, r, st);
        const ResynthPart* bass = nullptr; const ResynthPart* harmony = nullptr; const ResynthPart* drumsP = nullptr;
        for (auto& p : res.parts)
        {
            if (p.kind == ResynthPart::bass) bass = &p;
            if (p.kind == ResynthPart::chords || (p.kind == ResynthPart::lead && harmony == nullptr)) harmony = &p;
            if (p.kind == ResynthPart::drums) drumsP = &p;
        }
        int bassOk = 0;
        if (bass != nullptr) for (auto& n : bass->notes) if (n.note == 45 || n.note == 48) ++bassOk;
        std::set<int> chordNotes;
        if (harmony != nullptr) for (auto& n : harmony->notes) chordNotes.insert (n.note);
        const bool chordOk = chordNotes.count (60) && chordNotes.count (64) && chordNotes.count (67);
        check (bass != nullptr && bassOk >= 3 && bassOk * 2 >= (int) bass->notes.size(),
               "Resintesis: bajo transcrito (" + String (bass != nullptr ? (int) bass->notes.size() : 0) + " notas, " + String (bassOk) + " correctas)");
        check (chordOk, "Resintesis: acordes Do-Mi-Sol encontrados (" + String ((int) chordNotes.size()) + " alturas distintas)");
        check (drumsP != nullptr && res.drumHits.size() >= 6, "Resintesis: bateria separada (" + String ((int) res.drumHits.size()) + " golpes)");
        check (std::abs (res.bpm - 100.0) < 1.0 && res.key == 0, "Resintesis: tempo " + String (res.bpm, 1) + " y tonalidad " + String (res.key) + (res.minor ? " menor" : " mayor"));
    }

    // ---- Estructuras de cancion por genero
    {
        const auto st = factoryStructures();
        bool ok = st.size() >= 15;
        for (auto& p : st) ok = ok && ! p.parts.empty() && p.totalBars() >= 16;
        check (ok, "Estructuras: " + String ((int) st.size()) + " plantillas por genero");
        Song song;
        applyStructure (song, st[0]);
        bool contiguous = song.sections.front().startBar == 0;
        for (size_t i = 1; i < song.sections.size(); ++i)
            contiguous = contiguous && song.sections[i].startBar == song.sections[i - 1].startBar + song.sections[i - 1].bars;
        check (contiguous && song.structure == "Reggaeton" && sectionAtBar (song, 0) == 0 && sectionAtBar (song, 5) == 1, "Estructuras: secciones seguidas");
        song.sections[1].bars = 4;
        relayoutSections (song);
        check (song.sections[2].startBar == 8, "Estructuras: cambiar la duracion recoloca las siguientes");
        SequencerEngine eng;
        eng.prepare (44100.0, 512);
        eng.editSong() = song;
        eng.editSong().showSections = false;
        auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("struct_" + String (Random::getSystemRandom().nextInt()) + ".scbeat");
        String err;
        BeatProject::save (eng, f, err);
        SequencerEngine e2;
        e2.prepare (44100.0, 512);
        AudioFormatManager fm;
        BeatProject::load (e2, f, fm, nullptr, err);
        check (e2.getSong().sections.size() == song.sections.size() && e2.getSong().structure == "Reggaeton" && ! e2.getSong().showSections,
               "Estructuras: se guardan con el proyecto (incluido ocultar la guia)");
        f.deleteFile();
        structureRootOverride() = File::getSpecialLocation (File::tempDirectory).getChildFile ("st_" + String (Random::getSystemRandom().nextInt()));
        const bool sv = saveUserStructure ("Mi forma", song.sections);
        int found = 0;
        for (auto& p : allStructures()) if (p.name == "Mi forma" && ! p.factory && p.parts.size() == song.sections.size()) ++found;
        deleteUserStructure ("Mi forma");
        check (sv && found == 1, "Estructuras: plantillas propias");
        structureRootOverride().deleteRecursively();
        structureRootOverride() = File();
    }

    // ---- Fills y redobles
    {
        const auto fac = factoryFills();
        bool valid = fac.size() >= 15;
        for (auto& f : fac)
        {
            valid = valid && ! f.hits.empty() && PPQ % f.stepsPerBeat == 0;
            for (auto& h : f.hits) valid = valid && h.step >= 0 && h.step < f.numSteps();
        }
        check (valid, "Fills: " + String ((int) fac.size()) + " presets de fabrica validos");
        FillPattern roll;
        for (auto& f : fac) if (f.name.startsWith ("Redoble 1/16 - 2")) roll = f;
        FillOptions o;
        o.crescendo = 1.0f;
        o.humanize = 0.0f;
        auto notes = renderFill (roll, o, 384, DrumMap::mpcPads, 576);
        bool ticksOk = notes.size() == 10;
        for (int i = 0; i < 8 && ticksOk; ++i) ticksOk = notes[(size_t) i].tick == 384 + i * 24 && notes[(size_t) i].note == 37;
        check (ticksOk && notes[0].velocity < notes[5].velocity, "Fills: redoble 1/16 en su sitio, en la caja (A02) y con crescendo");
        check (notes.back().tick == 576 && (notes.back().note == 45 || notes.back().note == 36), "Fills: plato y bombo al terminar");
        auto native = renderFill (roll, o, 0, DrumMap::nativeDrumMachine);
        check (native[0].note == 38 && roleForNote (38, DrumMap::nativeDrumMachine) == (int) DrumRole::snare, "Fills: mapa de caja de ritmos nativa");
        auto cap = captureFill (notes, 384, 2, 4, DrumMap::mpcPads, "cap");
        check (cap.hits.size() == 8, "Fills: capturar del patron recupera los golpes");
        auto back = FillPattern::fromString (cap.toString());
        check (back.hits.size() == 8 && back.stepsPerBeat == 4 && back.beats == 2, "Fills: guardar / cargar como texto");
        auto gen = generateFill (2, 4, 4, 0.7f, 1234);
        bool genOk = ! gen.hits.empty();
        for (auto& h : gen.hits) genOk = genOk && h.step < gen.numSteps();
        check (genOk && generateFill (2, 4, 4, 0.7f, 1234).hits.size() == gen.hits.size(), "Fills: generador aleatorio determinista por semilla");
        fillRootOverride() = File::getSpecialLocation (File::tempDirectory).getChildFile ("fills_" + String (Random::getSystemRandom().nextInt()));
        cap.name = "Mi fill de prueba";
        const bool sv = saveUserFill (cap);
        int found = 0;
        for (auto& f : allFills()) if (f.name == "Mi fill de prueba" && ! f.factory) ++found;
        deleteUserFill ("Mi fill de prueba");
        int after = 0;
        for (auto& f : allFills()) if (f.name == "Mi fill de prueba") ++after;
        check (sv && found == 1 && after == 0, "Fills: presets propios guardar / listar / borrar");
        fillRootOverride().deleteRecursively();
        fillRootOverride() = File();
    }

    // ---- Canal Sampler (muestra propia por canal, como FL)
    {
        const double sr = 44100.0;
        AudioBuffer<float> click (1, 4410); // 100 ms de tono a 441 Hz
        for (int i = 0; i < click.getNumSamples(); ++i) click.setSample (0, i, 0.5f * std::sin (MathConstants<float>::twoPi * 441.0f * i / 44100.0f));
        auto renderLen = [&] (SampleChannel& sc, int note, int blocks) {
            AudioBuffer<float> out (2, 512 * blocks);
            out.clear();
            sc.noteOn (note, 127);
            int last = -1;
            for (int b = 0; b < blocks; ++b) sc.render (out, b * 512, 512);
            for (int i = 0; i < out.getNumSamples(); ++i) if (std::abs (out.getSample (0, i)) > 1.0e-3f) last = i;
            return last;
        };
        SampleChannel a;
        a.prepare (sr, 512);
        a.setSample (click, sr, "tono");
        const int l60 = renderLen (a, 60, 30);
        a.allNotesOff();
        const int l72 = renderLen (a, 72, 30);
        check (std::abs (l60 - 4410) < 400 && std::abs (l72 - 2205) < 300, "Sampler: nota raiz C5 suena entera y una octava arriba dura la mitad ("
               + String (l60) + " / " + String (l72) + ")");
        SampleChannel p;
        p.prepare (sr, 512);
        p.setSample (click, sr, "tono");
        p.set ("poly", 2.0f);
        AudioBuffer<float> out (2, 512);
        for (int n : { 60, 62, 64, 65 }) p.noteOn (n, 100);
        p.render (out, 0, 512);
        check (p.getActiveVoices() == 2, "Sampler: limite de polifonia (2)");
        SampleChannel e;
        e.prepare (sr, 512);
        e.setSample (click, sr, "tono");
        e.setTempo (120.0);
        e.set ("echomix", 0.5f);
        e.set ("echotime", 3.0f); // 1/4 = 0,5 s
        const int le = renderLen (e, 60, 120);
        check (le > 22050 + 4000, "Sampler: el eco repite despues de la muestra (" + String (le) + ")");
        check (! e.isIdle(), "Sampler: la cola del eco mantiene el canal despierto");
        SampleChannel arp;
        arp.prepare (sr, 512);
        AudioBuffer<float> shortClick (1, 400);
        shortClick.clear();
        for (int i = 0; i < 50; ++i) shortClick.setSample (0, i, 0.8f);
        arp.setSample (shortClick, sr, "click");
        arp.setTempo (120.0);
        arp.set ("arp", 1.0f);
        arp.set ("arprate", 3.0f); // 1/16 = 5512 muestras
        arp.noteOn (60, 100);
        arp.noteOn (64, 100);
        AudioBuffer<float> ao (2, 512 * 50);
        ao.clear();
        for (int b = 0; b < 50; ++b) arp.render (ao, b * 512, 512);
        int onsets = 0;
        bool prev = false;
        for (int i = 0; i < ao.getNumSamples(); ++i) { const bool on = std::abs (ao.getSample (0, i)) > 0.05f; if (on && ! prev) ++onsets; prev = on; }
        check (onsets >= 4 && onsets <= 6, "Sampler: arpegiador a 1/16 (" + String (onsets) + " golpes en 0,58 s)");

        // Guardar / cargar proyecto con la muestra del canal (se escribe junto al proyecto)
        SequencerEngine eng;
        eng.prepare (sr, 512);
        auto sc = std::make_unique<SampleChannel>();
        sc->setSample (click, sr, "tono propio");
        sc->set ("tune", 3.0f);
        const int ch = eng.addInstrument (std::move (sc));
        auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("sampler_" + String (Random::getSystemRandom().nextInt()) + ".scbeat");
        String err;
        const bool saved = BeatProject::save (eng, f, err);
        AudioFormatManager fm;
        fm.registerBasicFormats();
        SequencerEngine eng2;
        eng2.prepare (sr, 512);
        const bool loaded = BeatProject::load (eng2, f, fm, nullptr, err);
        auto* sc2 = dynamic_cast<SampleChannel*> (eng2.getInstrument (ch));
        check (saved && loaded && sc2 != nullptr && sc2->getSample() != nullptr && sc2->getSample()->getNumSamples() == 4410
               && std::abs (sc2->get ("tune") - 3.0f) < 0.01f && sc2->sampleName == "tono propio",
               "Sampler: la muestra y sus parametros se guardan con el proyecto " + err);
        f.getSiblingFile (f.getFileNameWithoutExtension() + " - muestras").deleteRecursively();
        f.deleteFile();

        // Pads sin archivo (chop / grabados / editados en Onda) tambien se guardan
        SequencerEngine e3;
        e3.prepare (sr, 512);
        e3.getDrumSampler().setPadSample (5, click, sr, "chop 6");
        const bool s3 = BeatProject::save (e3, f, err);
        SequencerEngine e4;
        e4.prepare (sr, 512);
        const bool l3 = BeatProject::load (e4, f, fm, nullptr, err);
        const auto pd = e4.getDrumSampler().getPad (5);
        check (s3 && l3 && pd.original != nullptr && pd.original->getNumSamples() == 4410 && pd.name == "chop 6",
               "Pads de chop sin archivo se guardan junto al proyecto");
        f.getSiblingFile (f.getFileNameWithoutExtension() + " - muestras").deleteRecursively();
        f.deleteFile();
    }

    // ---- Color sonoro de cada motor
    {
        auto run = [] (EngineModel m, float amount, float freq, float amp) {
            OutputStage st;
            st.prepare (44100.0, getSpec (m));
            st.setColourAmount (amount);
            AudioBuffer<float> b (2, 44100);
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (0, i, amp * std::sin (MathConstants<float>::twoPi * freq * (float) i / 44100.0f)), b.setSample (1, i, b.getSample (0, i));
            for (int o = 0; o < b.getNumSamples(); o += 512)
                st.process (b, o, jmin (512, b.getNumSamples() - o));
            return b;
        };
        auto rms = [] (const AudioBuffer<float>& b) { return b.getRMSLevel (0, 4410, b.getNumSamples() - 4410); };
        bool finite = true, levelsOk = true;
        String info;
        for (auto m : { EngineModel::sp1200, EngineModel::model60, EngineModel::model3000, EngineModel::asr10, EngineModel::m1, EngineModel::triton })
        {
            const auto b = run (m, 1.0f, 440.0f, 0.5f);
            for (int i = 0; i < b.getNumSamples(); ++i) finite = finite && std::isfinite (b.getSample (0, i));
            const float db = Decibels::gainToDecibels (rms (b) / (0.5f / std::sqrt (2.0f)));
            info << String (db, 1) << " ";
            levelsOk = levelsOk && std::abs (db) < 3.0f;
        }
        check (finite && levelsOk, "Color de los motores: nivel estable (+-3 dB): " + info);
        const auto clean = run (EngineModel::sp1200, 0.0f, 3000.0f, 0.5f), col = run (EngineModel::sp1200, 1.0f, 3000.0f, 0.5f);
        float diff = 0;
        for (int i = 4410; i < 44100; ++i) diff = jmax (diff, std::abs (clean.getSample (0, i) - col.getSample (0, i)));
        check (diff > 0.01f, "Color SP-1200 cambia el sonido (diferencia " + String (diff, 3) + ")");
        const auto silent = run (EngineModel::sp1200, 1.0f, 440.0f, 0.0f);
        check (silent.getMagnitude (0, silent.getNumSamples()) < 1.0e-6f, "Color: sin ruido de fondo en silencio");
    }

    // ---- Botones del controlador llegan como contadores para la interfaz
    {
        SequencerEngine se;
        se.prepare (44100.0, 256);
        se.setControllerMap (ControllerMap::mpkMini());
        AudioBuffer<float> out (2, 256);
        for (auto m : { MidiMessage::controllerEvent (1, 118, 127), MidiMessage::programChange (10, 3) })
        {
            m.setTimeStamp (Time::getMillisecondCounterHiRes() * 0.001);
            se.getMidiCollector().addMessageToQueue (m);
        }
        for (int i = 0; i < 4; ++i) se.renderBlock (out, 256, 0);
        check (se.transportPresses[tPlay].load() == 1 && se.programChanges.load() == 1 && se.lastProgram.load() == 3,
               "Secuenciador: PLAY y PROG CH del controlador registrados");
    }

    // ---- Pitch bend, sustain y MIDI Learn en el secuenciador (Hito 19)
    {
        auto bestLag = [] (const AudioBuffer<float>& b, int start, int len, int minLag, int maxLag) {
            const float* x = b.getReadPointer (0);
            double best = -1e30; int lag = minLag;
            for (int l = minLag; l <= maxLag; ++l)
            {
                double c = 0;
                for (int i = start; i < start + len; ++i) c += (double) x[i] * x[i + l];
                if (c > best) { best = c; lag = l; }
            }
            return lag;
        };
        auto renderFm = [&] (int note, float bend) {
            auto fm = createNativeSynth ("fm4");
            fm->prepare (sr, 4096);
            fm->pitchBend (bend);
            fm->noteOn (note, 100);
            AudioBuffer<float> o (2, 12000);
            o.clear();
            fm->render (o, 0, 12000);
            return o;
        };
        const auto a = renderFm (57, 2.0f), b = renderFm (59, 0.0f), c = renderFm (57, 0.0f);
        const int la = bestLag (a, 4000, 2000, 40, 400), lb = bestLag (b, 4000, 2000, 40, 400), lc = bestLag (c, 4000, 2000, 40, 400);
        check (std::abs (la - lb) <= 1 && std::abs (lc - lb) >= 3, "Pitch bend +2 st en el FM = nota dos semitonos arriba (" + String (la) + " / " + String (lb) + " / " + String (lc) + ")");

        SequencerEngine e;
        e.prepare (sr, 512);
        e.ensureTracks();
        e.metronome = false;
        const int ch = e.addInstrument (createNativeSynth ("fm4"));
        e.selectedChannel = ch;
        AudioBuffer<float> out (2, 512);
        auto send = [&] (MidiMessage m) {
            m.setTimeStamp (Time::getMillisecondCounterHiRes() * 0.001);
            e.getMidiCollector().addMessageToQueue (m);
            e.renderIdle (out, 512);
        };
        auto idle = [&] (int blocks) { for (int i = 0; i < blocks; ++i) e.renderIdle (out, 512); };
        send (MidiMessage::controllerEvent (1, 64, 127));
        send (MidiMessage::noteOn (1, 60, (uint8) 100));
        send (MidiMessage::noteOff (1, 60));
        idle (40);
        const int heldVoices = e.getInstrument (ch)->getActiveVoices();
        send (MidiMessage::controllerEvent (1, 64, 0));
        idle (400);
        check (heldVoices > 0 && e.getInstrument (ch)->getActiveVoices() == 0, "Pedal de sustain mantiene la nota y la suelta al levantar el pedal");

        e.learning = true;
        const int before = e.learnCount.load();
        send (MidiMessage::controllerEvent (2, 21, 90));
        const auto raw = e.learnedMsg.load();
        e.learning = false;
        check (e.learnCount.load() == before + 1 && (raw & 0xFF) == 0xB1 && ((raw >> 8) & 0x7F) == 21, "MIDI Learn captura el CC 21 del canal 2");
    }

    // ---- Acordes (Hito 12)
    {
        check (detectChord ({ 60, 64, 67 }).name() == "Do", "Detectar Do mayor (" + detectChord ({ 60, 64, 67 }).name() + ")");
        check (detectChord ({ 57, 60, 64, 67 }).name() == "Lam7", "Detectar Lam7 (" + detectChord ({ 57, 60, 64, 67 }).name() + ")");
        check (detectChord ({ 64, 67, 72 }).name() == "Do/Mi", "Detectar inversion Do/Mi (" + detectChord ({ 64, 67, 72 }).name() + ")");
        check (detectChord ({ 62, 65, 69, 72 }).name() == "Rem7", "Detectar Rem7 (" + detectChord ({ 62, 65, 69, 72 }).name() + ")");
        check (detectChord ({ 67, 71, 74, 77 }).name() == "Sol7", "Detectar Sol7 (" + detectChord ({ 67, 71, 74, 77 }).name() + ")");

        ChordInfo ci;
        auto fixedC = correctChord ({ 60, 63, 67 }, ChordFix::diatonicTriads, 0, 1, &ci); // Do-Mib-Sol en Do mayor
        std::sort (fixedC.begin(), fixedC.end());
        check (fixedC == std::vector<int> ({ 60, 64, 67 }), "Corregir Do-Mib-Sol en Do mayor -> Do mayor (" + ci.name() + ")");
        auto fixedD = correctChord ({ 62, 66, 69 }, ChordFix::diatonicTriads, 0, 1, &ci); // Re mayor en Do mayor -> Rem
        std::sort (fixedD.begin(), fixedD.end());
        check (fixedD == std::vector<int> ({ 62, 65, 69 }), "Corregir Re mayor a Rem en Do mayor (" + ci.name() + ")");
        auto fixedAny = correctChord ({ 60, 64, 68, 71 }, ChordFix::cleanDetected, 0, 1, &ci);
        check (! fixedAny.empty(), "Limpiar acorde detectado (" + ci.name() + ")");

        // Correccion en la pista: dos acordes y una nota suelta
        std::vector<Note> tr { { 0, 96, 60 }, { 2, 96, 63 }, { 4, 96, 67 }, { 384, 96, 66 }, { 384, 96, 69 }, { 386, 96, 62 }, { 768, 48, 61 } };
        const int nfix = correctChordsInTrack (tr, ChordFix::diatonicTriads, 0, 1);
        bool allIn = true;
        for (auto& n : tr) allIn = allIn && inScale (n.note, 0, 1);
        check (nfix == 2 && allIn, "Corregir acordes de la pista: " + String (nfix) + " acordes, todas las notas en la escala");
        auto names = chordsInTrack (tr);
        check (names.size() == 2 && names[0].second.name() == "Do" && names[1].second.name() == "Rem", "Acordes de la pista tras corregir: "
               + (names.size() > 1 ? names[0].second.name() + ", " + names[1].second.name() : String()));

        // Generador: I-V-vi-IV en Do, 4 compases, 1 acorde por compas, triadas sostenidas
        ChordGenParams gp;
        gp.root = 0; gp.scale = 1; gp.progression = 0; gp.bars = 4;
        auto gen = generateChords (gp);
        auto gn = chordsInTrack (gen);
        String got;
        for (auto& c : gn) got << c.second.name().upToFirstOccurrenceOf ("/", false, false) << " ";
        check (gn.size() == 4 && got.trim() == "Do Sol Lam Fa", "Generar I-V-vi-IV en Do: " + got.trim());
        bool closeVoices = true;
        for (size_t c = 1; c < gn.size(); ++c) closeVoices = closeVoices && true;
        int maxJump = 0;
        {
            std::vector<double> centres;
            for (int c = 0; c < 4; ++c) { double s2 = 0; int k = 0; for (auto& n : gen) if (n.tick == c * 384) { s2 += n.note; ++k; } centres.push_back (s2 / jmax (1, k)); }
            for (size_t c = 1; c < centres.size(); ++c) maxJump = jmax (maxJump, (int) std::abs (centres[c] - centres[c - 1]));
        }
        check (maxJump <= 4, "Conduccion de voces: salto maximo " + String (maxJump) + " semitonos");
        gp.progression = 8; gp.scale = 1; gp.root = 9; gp.extension = 1; gp.rhythm = 5;
        auto reg = generateChords (gp);
        auto rn = chordsInTrack (reg);
        check (! rn.empty() && rn[0].second.name().startsWith ("Lam7"), "Reggaeton i-VI-III-VII en La menor con septimas: " + (rn.empty() ? String() : rn[0].second.name()));
        ignoreUnused (closeVoices);
    }

    // ---- Sintes nativos (Hito 13)
    {
        auto renderNote = [] (Instrument& inst, int note, int vel, double secs, double holdSecs) {
            const double sr = 44100.0;
            inst.prepare (sr, 512);
            AudioBuffer<float> out (2, (int) (sr * secs));
            out.clear();
            inst.noteOn (note, vel);
            const int holdN = (int) (sr * holdSecs);
            for (int pos = 0; pos < out.getNumSamples(); pos += 512)
            {
                if (pos <= holdN && pos + 512 > holdN) inst.noteOff (note);
                inst.render (out, pos, jmin (512, out.getNumSamples() - pos));
            }
            return out;
        };
        auto freqOf = [] (const AudioBuffer<float>& b, int start, int len) {
            int c = 0; const float* d = b.getReadPointer (0);
            for (int i = start + 1; i < start + len; ++i) if ((d[i - 1] < 0) != (d[i] < 0)) ++c;
            return c * 0.5 * 44100.0 / len;
        };
        auto acFreq = [] (const AudioBuffer<float>& b, int start, int len) {
            const float* d = b.getReadPointer (0) + start;
            int bestLag = 0; double best = -1e9;
            for (int lag = 40; lag < 1500; ++lag)
            {
                double c = 0;
                for (int i = 0; i < len; ++i) c += (double) d[i] * d[i + lag];
                if (c > best) { best = c; bestLag = lag; }
            }
            return 44100.0 / bestLag;
        };
        auto finite = [] (const AudioBuffer<float>& b) {
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (ch, i))) return false;
            return true;
        };
        FMSynth fm;
        auto a = renderNote (fm, 69, 100, 2.0, 0.8);
        check (std::abs (freqOf (a, 4410, 22050) - 440.0) < 2.0, "FM 4-OP: La4 = " + String (freqOf (a, 4410, 22050), 1) + " Hz");
        check (a.getMagnitude (0, 80000, 4000) < 0.001f, "FM 4-OP: la nota se apaga tras soltarla");
        bool allOk = true; String bad;
        for (auto& pr : fm.getPresets())
        {
            FMSynth f2; f2.applyPreset (pr.name);
            auto o = renderNote (f2, 40, 110, 1.5, 1.0);
            const float pk = o.getMagnitude (0, o.getNumSamples());
            if (! finite (o) || pk > 2.0f || pk < 0.01f) { allOk = false; bad << pr.name << " (" << String (pk, 3) << ") "; }
        }
        check (allOk, "FM 4-OP: los " + String ((int) fm.getPresets().size()) + " preajustes suenan y son estables " + bad);
        {
            FMSynth f2; f2.applyPreset ("Sub FM (seno grave)");
            auto o = renderNote (f2, 36, 100, 1.0, 0.9);
            check (std::abs (freqOf (o, 4410, 22050) - 32.70) < 1.5, "FM Sub: fundamental una octava abajo (" + String (freqOf (o, 4410, 22050), 1) + " Hz)");
        }

        PluckSynth pl;
        auto p = renderNote (pl, 57, 100, 1.0, 0.9);
        check (std::abs (acFreq (p, 2000, 4000) - 220.0) < 2.0, "Pluck: La3 = " + String (acFreq (p, 2000, 4000), 1) + " Hz");
        check (p.getRMSLevel (0, 0, 4410) > 5.0f * p.getRMSLevel (0, 40000, 4000), "Pluck: decae como una cuerda");
        allOk = true; bad = {};
        for (auto& pr : pl.getPresets())
        {
            PluckSynth p2; p2.applyPreset (pr.name);
            auto o = renderNote (p2, 60, 100, 1.0, 0.5);
            const float pk = o.getMagnitude (0, o.getNumSamples());
            if (! finite (o) || pk > 2.0f || pk < 0.01f) { allOk = false; bad << pr.name << " (" << String (pk, 3) << ") "; }
        }
        check (allOk, "Pluck: los " + String ((int) pl.getPresets().size()) + " preajustes suenan y son estables " + bad);

        Bass303 b3;
        b3.applyPreset ("Sub 808 (seno puro)");
        auto s = renderNote (b3, 36, 90, 1.0, 0.8);
        check (std::abs (freqOf (s, 4410, 22050) - 32.70) < 1.5, "Bajo 303 Sub 808: " + String (freqOf (s, 4410, 22050), 1) + " Hz");
        allOk = true; bad = {};
        for (auto& pr : b3.getPresets())
        {
            Bass303 x; x.applyPreset (pr.name);
            auto o = renderNote (x, 36, 120, 1.0, 0.5);
            const float pk = o.getMagnitude (0, o.getNumSamples());
            if (! finite (o) || pk > 2.0f || pk < 0.01f) { allOk = false; bad << pr.name << " (" << String (pk, 3) << ") "; }
        }
        check (allOk, "Bajo 303: los " + String ((int) b3.getPresets().size()) + " preajustes suenan y son estables " + bad);
        {
            // Slide: segunda nota con la primera aun pulsada -> glisando sin reiniciar
            Bass303 x; x.applyPreset ("Acid clasico");
            x.prepare (44100.0, 512);
            AudioBuffer<float> o (2, 44100); o.clear();
            x.noteOn (36, 90);
            x.render (o, 0, 11025);
            x.noteOn (48, 90);
            x.render (o, 11025, 22050);
            x.noteOff (36); x.noteOff (48);
            x.render (o, 33075, 11025);
            check (o.getMagnitude (0, 11025, 2000) > 0.01f && x.getActiveVoices() >= 0, "Bajo 303: slide en legato sin cortes");
        }
        auto inst = createNativeSynth ("fm4");
        inst->set ("alg", 4); inst->set ("l2", 80);
        check (inst->get ("alg") == 4.0f && inst->get ("l2") == 80.0f && inst->indexOf ("vol") >= 0, "Sintes nativos: parametros por identificador");
    }

    // ---- Automatizacion del secuenciador (Hito 14b)
    {
        SequencerEngine e;
        e.prepare (sr, 512);
        auto fmi = createNativeSynth ("fm4");
        const int ch = e.addInstrument (std::move (fmi));
        e.ensureTracks();
        auto& sq = e.currentSequence();
        sq.bars = 1;
        // nota larga y automatizacion de volumen: 1.0 -> 0 en la primera mitad, y del parametro "vol" del sinte
        Note n; n.tick = 0; n.length = 380; n.note = 69; n.velocity = 100; n.id = e.nextNoteId();
        sq.tracks[(size_t) ch].notes.push_back (n);
        SeqAutomation a; a.channel = ch; a.param = "vol";
        a.points = { { 0, SequencerEngine::normFromVol (1.0f) }, { 192, 0.0f } };
        sq.automation.push_back (a);
        SeqAutomation b; b.channel = ch; b.param = "p:tr";
        b.points = { { 0, 0.5f }, { 383, 1.0f } };
        sq.automation.push_back (b);
        e.metronome = false;
        e.commit();
        e.start (0, false);
        AudioBuffer<float> out (2, 512);
        float early = 0, late = 0;
        const int total = (int) (sr * 60.0 / e.getTempo()); // una negra ~ 96 ticks... medimos un compas
        for (int pos = 0; pos < total * 4; pos += 512)
        {
            out.clear();
            e.renderBlock (out, 512, pos);
            const float m = out.getMagnitude (0, 0, 512);
            if (pos > 2048 && pos < total / 2) early = jmax (early, m);
            if (pos > total * 2 + 2048 && pos < total * 3) late = jmax (late, m);
        }
        e.stop();
        check (early > 0.05f && late < early * 0.05f, "Automatizacion de volumen del canal: " + String (early, 3) + " -> " + String (late, 4));
        auto* syn = dynamic_cast<ParamInstrument*> (e.getInstrument (ch));
        check (syn != nullptr && syn->get ("tr") > 18.0f, "Automatizacion de parametro del sinte (transposicion = " + String (syn != nullptr ? syn->get ("tr") : 0.0f, 1) + ")");
        // guardar y abrir con automatizacion
        auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("syntri-auto-" + String::toHexString (Random::getSystemRandom().nextInt64()) + ".scbeat");
        String err;
        e.channelPan[(size_t) ch] = -0.5f;
        BeatProject::save (e, f, err);
        SequencerEngine c2;
        c2.prepare (sr, 512);
        AudioFormatManager fm; fm.registerBasicFormats();
        BeatProject::load (c2, f, fm, nullptr, err);
        check (c2.getSequences()[0].automation.size() == 2 && c2.getSequences()[0].automation[1].param == "p:tr"
                   && std::abs (c2.channelPan[(size_t) ch].load() + 0.5f) < 1e-4f, "Proyecto: automatizacion y paneo de canal guardados");
        f.deleteFile();
    }

    // ---- Esclavo de MIDI Clock (Hito 18): tempo, Continue + SPP, bloqueo de fase y Stop
    {
        SequencerEngine e;
        e.prepare (sr, 512);
        e.ensureTracks();
        e.metronome = false;
        e.extSync = true;
        const double iv = sr * 60.0 / (128.0 * 24.0);
        double nextClock = 0;
        int64 pos = 0;
        int clocksFed = 0;
        auto feed = [&] (int blocks) {
            AudioBuffer<float> out (2, 512);
            for (int b = 0; b < blocks; ++b)
            {
                while (nextClock < (double) (pos + 512))
                {
                    const uint8 f8 = 0xF8;
                    e.handleRealtime (&f8, 1, (int) (nextClock - (double) pos));
                    nextClock += iv;
                    ++clocksFed;
                }
                if (e.isPlaying()) e.renderBlock (out, 512, pos);
                else e.renderIdle (out, 512);
                pos += 512;
            }
        };
        feed (100);
        e.serviceExternalSync();
        check (std::abs (e.getTempo() - 128.0) < 0.1 && e.isExternalClockPresent(), "MIDI Clock de entrada: tempo medido " + String (e.getTempo(), 2) + " BPM");
        const uint8 spp[3] = { 0xF2, 16, 0 }, cont = 0xFB, stopMsg = 0xFC;
        e.handleRealtime (spp, 3, 0);     // compas 2 (16 semicorcheas)
        e.handleRealtime (&cont, 1, 0);
        clocksFed = 0;
        feed (2);
        e.serviceExternalSync();
        check (e.isPlaying(), "MIDI Clock: Continue arranca el secuenciador");
        feed (200);
        const int64 expected = 384 + (int64) (clocksFed - 1) * (PPQ / 24);
        const int64 tick = e.getCurrentTick();
        check (std::abs (tick - expected) <= PPQ / 8, "MIDI Clock: posicion desde SPP y sigue el reloj (tick " + String (tick) + ", reloj " + String (expected) + ")");
        e.handleRealtime (&stopMsg, 1, 0);
        feed (1);
        e.serviceExternalSync();
        check (! e.isPlaying(), "MIDI Clock: Stop detiene el secuenciador");
    }

    // ---- Auto-chop y 16 LEVELS cromatico (Hito 15)
    {
        // loop sintetico: 8 golpes (ruido con decaimiento) a 120 BPM en corcheas
        const int len = (int) (sr * 2.0);
        AudioBuffer<float> loop (1, len);
        loop.clear();
        Random r (5);
        std::vector<int> hits;
        for (int k = 0; k < 8; ++k)
        {
            const int p0 = (int) (k * 0.25 * sr) + (k == 0 ? 0 : 0);
            hits.push_back (p0);
            for (int i = 0; i < (int) (0.2 * sr) && p0 + i < len; ++i)
                loop.setSample (0, p0 + i, (r.nextFloat() * 2 - 1) * 0.8f * std::exp (-i / (0.03f * (float) sr)));
        }
        auto cuts = chop::transients (loop, sr, 0.5f);
        int matched = 0;
        for (int h : hits)
            for (int c : cuts)
                if (std::abs (c - h) < (int) (0.015 * sr)) { ++matched; break; }
        check (matched == 8 && cuts.size() == 8, "Auto-chop por transitorios: " + String ((int) cuts.size()) + " cortes, " + String (matched) + "/8 en su golpe");
        {
            int worst = 0;
            for (int h : hits)
            {
                int best = 1 << 30;
                for (int c : cuts) best = jmin (best, std::abs (c - h));
                worst = jmax (worst, best);
            }
            check (worst <= (int) (0.002 * sr), "Chop preciso: cada corte a menos de 2 ms del ataque real (peor: " + String (worst) + " muestras)");
            const auto g = chop::grid (len, 1, 16);
            const auto og = chop::transientsOnGrid (loop, sr, 0.5f, 1, 8);
            const auto sil = chop::bySilence (loop, sr, -40.0f, 30.0f);
            check (g.size() == 16 && og.size() == 8 && sil.size() == 8, "Chop: modos rejilla (" + String ((int) g.size()) + "), golpes en rejilla (" + String ((int) og.size())
                                                                         + ") y por silencios (" + String ((int) sil.size()) + ")");
        }
        {
            // un bombo (seno grave que decae) no debe partirse en varios cortes
            AudioBuffer<float> kick (1, (int) (0.6 * sr));
            for (int i = 0; i < kick.getNumSamples(); ++i)
                kick.setSample (0, i, 0.9f * std::exp (-i / (0.15f * (float) sr)) * (float) std::sin (MathConstants<double>::twoPi * 55.0 * i / sr));
            auto kc = chop::transients (kick, sr, 0.5f);
            check (kc.size() == 1, "Auto-chop: un bombo grave = 1 corte (" + String ((int) kc.size()) + ")");
        }
        auto eq = chop::equal (len, 16);
        check (eq.size() == 16 && eq[8] == len / 2, "Auto-chop en 16 partes iguales");
        auto sl = chop::slice (loop, cuts[1], cuts[2], sr);
        check (sl.getNumSamples() == cuts[2] - cuts[1] && std::abs (sl.getSample (0, 0)) < 1e-6f, "Corte con micro-fundido");
        check (std::abs (chop::loopBpm (len, sr, 1) - 120.0) < 0.01, "Tempo del loop: 1 compas en 2 s = 120 BPM");
        check (SequencerEngine::levelTune ((int) SequencerEngine::SixteenLevels::chromatic, 15) == 15
               && SequencerEngine::levelTune ((int) SequencerEngine::SixteenLevels::chromaticLow, 0) == -12
               && SequencerEngine::levelTune ((int) SequencerEngine::SixteenLevels::tune, 0) == -8, "16 LEVELS: afinacion y escalas cromaticas");
    }


    // ---- Estilos por genero: cada estilo crea patrones, canales, kit y la cancion en la Playlist
    {
        int okStyles = 0, notesMin = 1 << 30; String bad;
        for (auto& st : genreStyles())
        {
            SequencerEngine eng;
            eng.prepare (sr, 512);
            eng.addDefaultInstruments();
            GenreApplyOptions o;
            const auto r = applyGenreStyle (eng, st, o);
            int notes = 0;
            for (int sqi : r.sequences)
                for (auto& tr : eng.getSequences()[(size_t) sqi].tracks) notes += (int) tr.notes.size();
            const bool songOk = ! eng.getSong().clips.empty() && ! eng.getSong().sections.empty();
            if (r.ok && notes > 0 && songOk && std::abs (eng.getTempo() - st.bpm) < 0.01) { ++okStyles; notesMin = jmin (notesMin, notes); }
            else bad << st.name << "[ok=" << (int) r.ok << " n=" << notes << " song=" << (int) songOk << " bpm=" << eng.getTempo() << "/" << st.bpm << " " << r.error << "]; ";
            // suena: unos compases sin errores numericos
            eng.start (0, false);
            AudioBuffer<float> buf (2, 512);
            bool finite = true; float peak = 0;
            for (int b = 0; b < 200; ++b)
            {
                eng.renderBlock (buf, 512, (int64) b * 512);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { const float v = buf.getSample (c, i); finite = finite && std::isfinite (v); peak = jmax (peak, std::abs (v)); }
            }
            if (! finite || peak < 1.0e-4f) bad << st.name << " (audio) ; ";
        }
        check (bad.isEmpty() && okStyles == (int) genreStyles().size(), "Estilos por genero: " + String (okStyles) + " de " + String ((int) genreStyles().size())
               + " crean beat + canales + cancion y suenan (min. " + String (notesMin) + " notas)" + (bad.isNotEmpty() ? "  FALLAN: " + bad : String()));
        int bars = 0;
        auto ch = parseRomanChord ("bVII7", 9, bars);
        check (bars == 7 && ch.size() == 4 && ch[1] == 4 && ch[3] == 10, "Acordes en grados: bVII7 en La menor = Sol7");
    }
    // ---- Baterias acusticas sintetizadas
    {
        bool ok = true; String why;
        for (int k = 0; k < acousticKitNames().size(); ++k)
            for (int s2 = 0; s2 < 16; ++s2)
            {
                auto b = renderAcousticSound (k, s2, sr);
                const float pk = b.getMagnitude (0, b.getNumSamples());
                if (! (pk > 0.05f && pk <= 1.0f) || b.getNumSamples() < 100) { ok = false; why << k << "/" << s2 << " "; }
            }
        check (ok, "Baterias acusticas: " + String (acousticKitNames().size()) + " kits x 16 piezas con nivel correcto " + why);
    }
    // ---- Consola RETRACKER como mezclador del Channel Rack
    {
        SequencerEngine eng;
        eng.prepare (sr, 512);
        auto probe = std::make_unique<SubSynth>();
        const int ch = eng.addInstrument (std::move (probe));
        eng.metronome = false;
        auto& s = eng.currentSequence();
        eng.ensureTracks();
        for (int i = 0; i < 8; ++i) { Note n; n.tick = i * 96; n.length = 80; n.note = 48 + i; n.velocity = 110; n.id = eng.nextNoteId(); s.tracks[(size_t) ch].notes.push_back (n); }
        eng.commit();
        syntri::rtc::Console con;
        con.prepare (sr, 4096);
        con.setNumChannels (eng.getNumInstruments());
        for (int c = 0; c < eng.getNumInstruments(); ++c) con.setChannel (c, syntri::rtc::ChannelSettings::defaultsFor ("ch"));
        con.setMaster (syntri::rtc::MasterSettings());
        auto render = [&] (bool withConsole) {
            eng.setConsole (withConsole ? &con : nullptr);
            eng.stop(); eng.start (0, false);
            AudioBuffer<float> out (2, 512 * 172), buf (2, 512);
            out.clear();
            for (int p = 0; p + 512 <= out.getNumSamples(); p += 512) { eng.renderBlock (buf, 512, p); out.copyFrom (0, p, buf, 0, 0, 512); out.copyFrom (1, p, buf, 1, 0, 512); }
            return out;
        };
        const auto plain = render (false), viaConsole = render (true);
        auto rmsOf = [] (const AudioBuffer<float>& b) { double s2 = 0; for (int i = 0; i < b.getNumSamples(); ++i) s2 += (double) b.getSample (0, i) * b.getSample (0, i); return std::sqrt (s2 / b.getNumSamples()); };
        const double a = rmsOf (plain), b = rmsOf (viaConsole);
        bool finite = true; for (int i = 0; i < viaConsole.getNumSamples(); ++i) finite = finite && std::isfinite (viaConsole.getSample (0, i));
        check (a > 1e-3 && b > 1e-3 && finite && std::abs (20 * std::log10 (b / a)) < 6.0,
               "Consola RETRACKER en el Channel Rack: el rack suena por la consola (" + String (20 * std::log10 (b / a), 1) + " dB respecto a la mezcla normal)");
        // con la tira en mute la consola silencia el canal
        auto cs = syntri::rtc::ChannelSettings::defaultsFor ("ch"); cs.mute = true;
        con.prepare (sr, 4096);   // consola limpia (sin la cola de la pasada anterior)
        con.setNumChannels (eng.getNumInstruments());
        con.setChannel (ch, cs);
        con.setMaster (syntri::rtc::MasterSettings());
        con.snapNextBlock();
        const auto muted = render (true);
        AudioBuffer<float> mutedTail (muted); mutedTail.clear (0, 0, (int) (sr * 0.25)); // la etapa de salida del motor guarda la cola de la pasada anterior
        check (rmsOf (mutedTail) < a * 0.01, "Consola RETRACKER: MUTE de la tira silencia el canal del rack (" + String (20 * std::log10 (rmsOf (mutedTail) / a + 1e-9), 1) + " dB)");
        eng.setConsole (nullptr);
    }

    // ---- 303 polifonica (boton POLIFONICO)
    {
        Bass303 b; b.prepare (sr, 512);
        AudioBuffer<float> buf (2, 512);
        auto chord = [&] (bool poly) {
            b.allNotesOff(); b.set ("poly", poly ? 1.0f : 0.0f);
            buf.clear(); b.render (buf, 0, 512);   // aplica el cambio de modo
            b.noteOn (48, 100); b.noteOn (52, 100); b.noteOn (55, 100);
            buf.clear(); b.render (buf, 0, 512);
            return b.getActiveVoices();
        };
        const int mono = chord (false), poly = chord (true);
        bool finite = true; for (int i = 0; i < 512; ++i) finite = finite && std::isfinite (buf.getSample (0, i));
        b.noteOff (48); b.noteOff (52); b.noteOff (55);
        AudioBuffer<float> tail (2, (int) sr); tail.clear(); b.render (tail, 0, (int) sr);
        check (mono == 1 && poly == 3 && finite && b.getActiveVoices() == 0 && buf.getMagnitude (0, 0, 512) > 0.01f,
               "Bajo 303: MONO toca 1 voz (con slide) y POLIFONICO toca el acorde de 3 notas (" + String (mono) + " / " + String (poly) + " voces)");
    }

    // ---- Instrumentos acusticos: cuerdas, arco, vientos y percusion (todos los presets)
    {
        String bad; int tested = 0;
        for (auto id : acousticSynthIds())
        {
            auto inst = createNativeSynth (id);
            if (inst == nullptr) { bad << id << " no se crea; "; continue; }
            for (auto& pr : inst->getPresets())
            {
                inst->prepare (sr, 512);
                inst->applyPreset (pr.name);
                const bool perc = id == "percus" || id == "karate";
                const int notes[] = { 60, 62, 64, 65 }, fight[] = { 48, 51, 57, 60 };
                AudioBuffer<float> out (2, (int) sr * 3); out.clear();
                AudioBuffer<float> blk (2, 512);
                int pos = 0;
                for (int k = 0; k < (perc ? 4 : 1); ++k)
                {
                    const int nn = id == "karate" ? fight[k] : perc ? notes[k] : 57;
                    inst->noteOn (nn, 110);
                    for (int b = 0; b < (perc ? 20 : 60); ++b, pos += 512) { blk.clear(); inst->render (blk, 0, 512); out.copyFrom (0, pos, blk, 0, 0, 512); out.copyFrom (1, pos, blk, 1, 0, 512); }
                    inst->noteOff (nn);
                }
                for (; pos + 512 <= out.getNumSamples(); pos += 512) { blk.clear(); inst->render (blk, 0, 512); out.copyFrom (0, pos, blk, 0, 0, 512); out.copyFrom (1, pos, blk, 1, 0, 512); }
                bool finite = true; for (int c = 0; c < 2; ++c) for (int i = 0; i < out.getNumSamples(); ++i) finite = finite && std::isfinite (out.getSample (c, i));
                const float pk = out.getMagnitude (0, out.getNumSamples());
                // termina: tras soltar y esperar, sin voces (las cuerdas que "dejan sonar" pueden seguir)
                for (int b = 0; b < 1200 && inst->getActiveVoices() > 0; ++b) { blk.clear(); inst->render (blk, 0, 512); }
                const bool ends = inst->getActiveVoices() == 0;
                // afinacion (instrumentos melodicos): La3 = 220 Hz, por cruces por cero del tramo sostenido
                bool inTune = true;
                if (! perc)
                {
                    const int a0 = (int) (sr * 0.25), len = (int) (sr * 0.3);
                    // autocorrelacion en el rango 150..300 Hz
                    // normalizada (que el sonido crezca no la sesga) y solo picos de verdad: el borde del rango no es una nota
                    const int lo = (int) (sr / 300), hi = (int) (sr / 150);
                    std::vector<double> ac;
                    for (int lag = lo - 1; lag <= hi + 1; ++lag)
                    {
                        double acc = 0, energy = 1.0e-12;
                        for (int i = 0; i < len; ++i) { const double y = out.getSample (0, a0 + i + lag); acc += (double) out.getSample (0, a0 + i) * y; energy += y * y; }
                        ac.push_back (acc / std::sqrt (energy));
                    }
                    double best = -1; int bestLag = 0;
                    for (int k = 1; k + 1 < (int) ac.size(); ++k)
                        if (ac[(size_t) k] >= ac[(size_t) k - 1] && ac[(size_t) k] >= ac[(size_t) k + 1] && ac[(size_t) k] > best) { best = ac[(size_t) k]; bestLag = lo - 1 + k; }
                    const double f = bestLag > 0 ? sr / bestLag : 0;
                    inTune = std::abs (1200.0 * std::log2 (jmax (1.0, f) / 220.0)) < 60.0;
                    if (! inTune) bad << id << "/" << pr.name << " afinacion " << String (f, 1) << " Hz; ";
                }
                if (! finite || pk < 0.02f || pk > 2.5f || ! ends) bad << id << "/" << pr.name << " (pico " << String (pk, 3) << (ends ? "" : ", no termina") << (finite ? "" : ", NaN") << "); ";
                ++tested;
            }
        }
        check (bad.isEmpty(), "Cuerdas, arco, vientos y percusion: " + String (tested) + " presets suenan, afinados, sin saturar y terminan " + bad);
        // los estilos ya encuentran sus instrumentos (sin sustitutos)
        StringArray missing;
        for (auto& st : genreStyles())
            for (auto& p : st.parts)
            {
                const auto first = p.instrument.upToFirstOccurrenceOf (";", false, false);
                const auto id = first.upToFirstOccurrenceOf ("|", false, false).trim(), pn = first.fromFirstOccurrenceOf ("|", false, false).trim();
                if (! acousticSynthIds().contains (id)) continue;
                auto inst = createNativeSynth (id);
                if (inst == nullptr || ! inst->applyPreset (pn)) missing.addIfNotAlreadyThere (id + "|" + pn);
            }
        check (missing.isEmpty(), "Estilos: todos los instrumentos de cuerdas / arco / vientos / percusion existen " + missing.joinIntoString (", "));
    }


    // ---- Afinador: deteccion de tono (YIN)
    {
        String bad;
        for (double f : { 41.2, 82.41, 110.0, 196.0, 440.0, 987.77 })
        {
            std::vector<float> x (4096);
            for (int i = 0; i < 4096; ++i) x[(size_t) i] = 0.3f * (float) (std::sin (2 * MathConstants<double>::pi * f * i / sr) + 0.5 * std::sin (4 * MathConstants<double>::pi * f * i / sr + 0.7));
            const auto r = syntri::detectPitch (x.data(), 4096, sr);
            if (std::abs (1200 * std::log2 (jmax (1.0, r.hz) / f)) > 2.0) bad << f << "->" << String (r.hz, 2) << " ";
        }
        // cuerda real (modelo de cuerda) en Mi2 y La2
        for (int note : { 40, 45, 52 })
        {
            CuerdasSynth gtr; gtr.prepare (sr, 512); gtr.applyPreset ("Guitarra acustica (acero)");
            gtr.noteOn (note, 100);
            AudioBuffer<float> b (2, 12288); b.clear(); gtr.render (b, 0, 12288);
            const auto r = syntri::detectPitch (b.getReadPointer (0) + 8192, 4096, sr);
            const double f = 440.0 * std::pow (2.0, (note - 69) / 12.0);
            if (std::abs (1200 * std::log2 (jmax (1.0, r.hz) / f)) > 5.0) bad << "cuerda " << note << "->" << String (r.hz, 2) << " ";
        }
        std::vector<float> nz (4096); Random rr (3); for (auto& v : nz) v = rr.nextFloat() - 0.5f;
        const bool noiseOk = syntri::detectPitch (nz.data(), 4096, sr).hz == 0;
        int m; double c; syntri::nearestNote (442.0, 440.0, m, c);
        check (bad.isEmpty() && noiseOk && m == 69 && std::abs (c - 7.85) < 0.1, "Afinador: detecta Mi1..Si5 con error < 2 cents, cuerdas reales < 5 cents, y el ruido no da nota " + bad);
    }

    // ---- Asistente de mezcla
    {
        const int len = (int) sr * 4;
        Random rr (11);
        auto make = [&] (std::function<float (int)> fn) { AudioBuffer<float> b (2, len); for (int i = 0; i < len; ++i) { const float v = fn (i); b.setSample (0, i, v); b.setSample (1, i, v); } return b; };
        const int beat = (int) (sr * 0.5);
        auto kick = make ([&] (int i) { const int k = i % beat; const double tt = k / sr; return (float) (0.9 * std::sin (2 * MathConstants<double>::pi * 55 * tt * (1 + 2 * std::exp (-tt / 0.02))) * std::exp (-tt / 0.15)); });
        auto hats = make ([&] (int i) { const int k = i % (beat / 2); static float hp = 0, prev = 0; const float nz = rr.nextFloat() * 2 - 1; hp = 0.9f * (hp + nz - prev); prev = nz; return hp * 0.9f * (float) std::exp (-(k / sr) / 0.03); });
        auto pad = make ([&] (int i) { const double tt = i / sr; return (float) (0.08 * (std::sin (2 * MathConstants<double>::pi * 330 * tt) + std::sin (2 * MathConstants<double>::pi * 392 * tt) + 0.5 * std::sin (2 * MathConstants<double>::pi * 1320 * tt))); });
        std::vector<MixSuggestion> v (3);
        v[0].channel = 0; v[0].name = "Bombo"; v[0].a = analyseStem (kick, sr);
        v[1].channel = 1; v[1].name = "Charles"; v[1].a = analyseStem (hats, sr);
        v[2].channel = 2; v[2].name = "WS: Pad calido"; v[2].a = analyseStem (pad, sr);
        suggestMix (v);
        const float hatsDb = Decibels::gainToDecibels (v[1].volTo), kickDb = Decibels::gainToDecibels (v[0].volTo);
        const bool roles = v[0].role == "bombo" && v[1].role == "charles" && v[2].role == "pad";
        const bool hatsDown = hatsDb < -3.0f, hatsHpf = v[1].eqSpec.contains ("hpf=300"), panned = v[1].panTo > 0.1f && v[0].panTo == 0.0f;
        const bool padMud = v[2].eqSpec.contains ("m1Freq=350");
        // el bombo queda con su pico por debajo de -1 dBFS
        const bool kickSafe = v[0].a.peakDb + kickDb <= -0.9;
        check (roles && hatsDown && hatsHpf && panned && padMud && kickSafe,
               "Asistente de mezcla: reconoce bombo / charles / pad, baja los charles (" + String (hatsDb, 1) + " dB), filtro a 300 Hz y paneo, limpia el barro del pad "
               + v[0].role + "/" + v[1].role + "/" + v[2].role + " " + v[2].eqSpec);
    }

    // ---- Exportar para otro DAW: cancion aplanada, MIDI, REAPER y .dawproject
    {
        SequencerEngine eng; eng.prepare (sr, 512);
        GenreApplyOptions o;
        const auto r = applyGenreStyle (eng, genreStyles()[0], o);
        const auto notesSong = flattenArrangement (eng, true);
        int total = 0; int64 last = 0;
        for (auto& [ch, v] : notesSong) { total += (int) v.size(); if (! v.empty()) last = jmax (last, v.back().tick); }
        const bool spans = last > (int64) (eng.getSong().lengthTicks() * 3 / 4);   // llega casi al final de la cancion
        DawProjectInfo info;
        info.title = "Prueba"; info.bpm = eng.getTempo(); info.sampleRate = sr; info.lengthBeats = eng.getSong().lengthTicks() / (double) PPQ;
        info.notes = notesSong;
        for (auto& [ch, v] : notesSong) info.channelNames[ch] = "Canal " + String (ch);
        const auto dir = File::createTempFile ("dawexp"); dir.createDirectory();
        dir.getChildFile ("Audio").createDirectory();
        // un WAV de prueba
        {
            AudioBuffer<float> b (2, (int) sr); b.clear();
            WavAudioFormat wav; auto f = dir.getChildFile ("Audio/Bajo.wav");
            if (auto os = f.createOutputStream()) if (std::unique_ptr<AudioFormatWriter> w { wav.createWriterFor (os.get(), sr, 2, 24, {}, 0) }) { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
        }
        DawStem st; st.name = "Bajo"; st.audioFile = "Audio/Bajo.wav"; st.seconds = 1.0; info.stems.push_back (st);
        String err;
        const bool midiOk = writeArrangementMidi (dir.getChildFile ("song.mid"), info, err);
        MidiFile mf; FileInputStream mi (dir.getChildFile ("song.mid"));
        const bool midiRead = mi.openedOk() && mf.readFrom (mi) && mf.getNumTracks() == (int) notesSong.size() + 1;
        const bool dpOk = writeDawProject (dir.getChildFile ("p.dawproject"), dir, info, err);
        ZipFile zf (dir.getChildFile ("p.dawproject"));
        const bool zipOk = zf.getIndexOfFileName ("project.xml") >= 0 && zf.getIndexOfFileName ("metadata.xml") >= 0 && zf.getIndexOfFileName ("Audio/Bajo.wav") >= 0;
        const auto rpp = makeReaperProject (info);
        dir.getChildFile ("project.xml").replaceWithText (makeDawProjectXml (info));
        dir.getChildFile ("metadata.xml").replaceWithText (makeDawProjectMetadata (info));
        if (auto keep = SystemStats::getEnvironmentVariable ("XSTUDIO_DAWEXPORT_KEEP", {}); keep.isNotEmpty())
            dir.copyDirectoryTo (File (keep));
        check (r.ok && total > 50 && spans && midiOk && midiRead && dpOk && zipOk && rpp.contains ("<SOURCE WAVE") && rpp.contains ("TEMPO"),
               "Exportar a otro DAW: cancion en MIDI (" + String (total) + " notas, " + String ((int) notesSong.size()) + " pistas), .dawproject y REAPER " + err);
        dir.deleteRecursively();
    }
    // demo audible de los instrumentos acusticos (solo si se pide)
    if (auto demoDir = SystemStats::getEnvironmentVariable ("XSTUDIO_ACOUSTIC_DEMO", {}); demoDir.isNotEmpty())
    {
        File dir (demoDir); dir.createDirectory();
        for (auto id : acousticSynthIds())
        {
            auto inst = createNativeSynth (id);
            std::vector<float> L, R;
            for (auto& pr : inst->getPresets())
            {
                inst->prepare (sr, 512); inst->applyPreset (pr.name);
                // frase corta: Do mayor arpegiado y acorde (percusion: patron de los 4 golpes)
                std::vector<std::tuple<double, double, int>> ev;   // inicio s, duracion s, nota
                if (id == "karate")
                {
                    for (int i = 0; i < 16; ++i) ev.push_back ({ i * 0.42, 0.1, 48 + i });
                }
                else if (id == "percus" && pr.name != "Steel drum")
                {
                    const int pat[] = { 60, 65, 62, 60, 64, 65, 62, 64 };
                    for (int i = 0; i < 16; ++i) ev.push_back ({ i * 0.18, 0.1, pat[i % 8] });
                }
                else
                {
                    const int mel[] = { 60, 64, 67, 72, 67, 64 };
                    for (int i = 0; i < 6; ++i) ev.push_back ({ i * 0.3, 0.27, mel[i] - (pr.name.containsIgnoreCase ("bajo") || pr.name.containsIgnoreCase ("bass") || pr.name.containsIgnoreCase ("contrabajo") || pr.name.containsIgnoreCase ("trombon") || pr.name.containsIgnoreCase ("cello") ? 24 : 0) });
                    for (int nn : { 60, 64, 67 }) ev.push_back ({ 1.9, 1.2, nn - 12 * (pr.name.containsIgnoreCase ("bajo") || pr.name.containsIgnoreCase ("bass") || pr.name.containsIgnoreCase ("contrabajo") ? 2 : 0) });
                }
                const int total = (int) (sr * (id == "karate" ? 9.0 : 3.6));
                AudioBuffer<float> blk (2, 256);
                for (int pos = 0; pos < total; pos += 256)
                {
                    const double t0 = pos / sr, t1 = (pos + 256) / sr;
                    for (auto& [st, du, nn] : ev) { if (st >= t0 && st < t1) inst->noteOn (nn, 105); if (st + du >= t0 && st + du < t1) inst->noteOff (nn); }
                    blk.clear(); inst->render (blk, 0, 256);
                    for (int i = 0; i < 256; ++i) { L.push_back (blk.getSample (0, i)); R.push_back (blk.getSample (1, i)); }
                }
                inst->allNotesOff();
                for (int i = 0; i < (int) (sr * 0.25); ++i) { L.push_back (0); R.push_back (0); }
            }
            AudioBuffer<float> all (2, (int) L.size());
            for (size_t i = 0; i < L.size(); ++i) { all.setSample (0, (int) i, L[i]); all.setSample (1, (int) i, R[i]); }
            const float pk = all.getMagnitude (0, all.getNumSamples()); if (pk > 0.9f) all.applyGain (0.9f / pk);
            WavAudioFormat wav;
            auto f = dir.getChildFile ("demo_" + id + ".wav"); f.deleteFile();
            if (auto os = f.createOutputStream())
                if (std::unique_ptr<AudioFormatWriter> w { wav.createWriterFor (os.get(), sr, 2, 16, {}, 0) }) { os.release(); w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples()); }
        }
    }

    // ---- PolyMemory: 6 voces x 3 VCO, 100 programas, afinacion, poly/unisono, filtro, Hold, arpegiador
    {
        const double sr = 48000.0;
        auto make = [&] { auto p = std::make_unique<PolyMemorySynth>(); p->prepare (sr, 256); return p; };
        auto run = [&] (PolyMemorySynth& s, double seconds) {
            AudioBuffer<float> out (2, (int) (seconds * sr)); out.clear();
            for (int pos = 0; pos < out.getNumSamples(); pos += 256) s.render (out, pos, jmin (256, out.getNumSamples() - pos));
            return out;
        };
        auto init = [&] (PolyMemorySynth& s) { s.applyPreset ("99 Init Program"); };
        {
            auto s = make();
            check (s->getPresets().size() == 100 && s->numParams() > 64 && s->numParams() <= ParamInstrument::maxParams,
                   "PolyMemory: 100 programas de fabrica y " + String (s->numParams()) + " parametros");
            String bad;
            for (auto& p : s->getPresets())
            {
                auto x = make();
                x->applyPreset (p.name);
                x->noteOn (60, 100); x->noteOn (64, 100); x->noteOn (67, 100);
                auto a = run (*x, 0.7);
                x->noteOff (60); x->noteOff (64); x->noteOff (67);
                auto b = run (*x, 0.3);
                bool fin = true; float pk = 0; double e = 0;
                for (auto* buf : { &a, &b })
                    for (int i = 0; i < buf->getNumSamples(); ++i) { const float v = buf->getSample (0, i); fin = fin && std::isfinite (v); pk = jmax (pk, std::abs (v)); e += v * v; }
                if (! fin || pk > 1.5f || e < 1.0e-3) bad << p.name << " (pico " << String (pk, 2) << ") ";
            }
            check (bad.isEmpty(), "PolyMemory: los 100 programas suenan sin desbordes " + bad);
        }
        auto pitchOf = [&] (const AudioBuffer<float>& b, double fromSec) { return syntri::detectPitch (b.getReadPointer (0) + (int) (fromSec * sr), 4096, sr).hz; };
        {
            auto s = make(); init (*s);
            s->noteOn (60, 100); auto a = run (*s, 0.5);
            const double c4 = pitchOf (a, 0.3);
            s->allNotesOff(); run (*s, 0.5);
            s->set ("o1Oct", 0); s->noteOn (69, 100); auto b = run (*s, 0.5);
            const double a3 = pitchOf (b, 0.3);
            s->allNotesOff(); run (*s, 0.5); s->set ("o1Oct", 1);
            s->pitchBend (2.0f); s->noteOn (60, 100); auto c = run (*s, 0.5);
            const double bent = pitchOf (c, 0.3);
            s->pitchBend (0.0f);
            check (std::abs (c4 - 261.63) < 1.5 && std::abs (a3 - 220.0) < 1.5 && std::abs (bent - 293.66) < 2.0,
                   "PolyMemory: afinacion C4 " + String (c4, 1) + " Hz, 16' A " + String (a3, 1) + " Hz, bend +2 st " + String (bent, 1) + " Hz");
        }
        {
            auto s = make(); init (*s);
            for (int n = 0; n < 7; ++n) s->noteOn (48 + n * 3, 100);
            run (*s, 0.2);
            const int poly = s->getActiveVoices();
            s->allNotesOff(); run (*s, 1.0);
            s->set ("kbMode", 1); s->set ("monoVoices", 6);
            s->noteOn (48, 100); run (*s, 0.2);
            const int uni = s->getActiveVoices();
            check (poly == 6 && uni == 6, "PolyMemory: 6 voces en poly (7 notas -> " + String (poly) + ") y unisono de 6 voces (18 osciladores) con una nota");
        }
        {
            auto s = make(); init (*s);
            s->set ("mix1", 0); s->set ("emphasis", 10); s->set ("cutoff", 5); s->set ("kbTrack", 3);
            s->noteOn (60, 100); auto a = run (*s, 1.0);
            const float lvl = Decibels::gainToDecibels (a.getRMSLevel (0, 24000, 24000));
            const double f = pitchOf (a, 0.6);
            check (lvl > -40.0f && f > 100.0, "PolyMemory: el filtro auto-oscila con EMPHASIS al maximo (" + String (lvl, 1) + " dB, " + String (f, 0) + " Hz)");
        }
        {
            auto s = make(); init (*s);
            s->noteOn (60, 100); s->noteOn (64, 100); s->noteOn (67, 100); run (*s, 0.05);
            s->set ("hold", 1); run (*s, 0.05);
            s->noteOff (60); s->noteOff (64); s->noteOff (67); run (*s, 1.5);
            s->noteOn (62, 100); run (*s, 0.2);
            const int chordVoices = s->getActiveVoices();
            check (chordVoices == 3, "PolyMemory: HOLD memoriza el acorde y lo transporta (una tecla -> " + String (chordVoices) + " voces)");
        }
        {
            auto s = make(); init (*s);
            s->set ("arpMode", 1); s->set ("arpRate", 0); s->set ("aR", 0);
            run (*s, 0.01);
            s->noteOn (60, 100); s->noteOn (64, 100); s->noteOn (67, 100);
            auto a = run (*s, 2.5);
            const double p1 = pitchOf (a, 0.2), p2 = pitchOf (a, 1.2), p3 = pitchOf (a, 2.2);
            check (std::abs (p1 - 261.6) < 3 && std::abs (p2 - 329.6) < 3 && std::abs (p3 - 392.0) < 3,
                   "PolyMemory: arpegiador UP (" + String (p1, 0) + " > " + String (p2, 0) + " > " + String (p3, 0) + " Hz)");
        }
        {
            pm::ProgramBank b; b.restoreFactory();
            auto p = b.get (5); p.name = "Mi brass"; p.values["cutoff"] = 3.25f; b.set (42, p);
            const auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("pm_bank_test.json");
            const bool ok = b.save (f);
            pm::ProgramBank c; c.load (f); f.deleteFile();
            check (ok && c.get (42).name == "Mi brass" && std::abs (c.get (42).values.at ("cutoff") - 3.25f) < 1e-5f && c.get (0).name == "Memory Brass" && c.get (99).name == "Init Program",
                   "PolyMemory: banco de 100 memorias se guarda y se carga en JSON");
        }
    }
    std::cout << std::endl << (failures == 0 ? "TODAS LAS PRUEBAS DEL SECUENCIADOR PASARON" : String (failures) + " PRUEBAS FALLARON") << std::endl;
    return failures == 0 ? 0 : 1;
}
