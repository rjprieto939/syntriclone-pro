// Prueba de extremo a extremo del host VST3: escanear, cargar, procesar, latencia y estado.
#include <JuceHeader.h>
#include <set>
#include <thread>
#include "ui/rtconsole/RtOffline.h"
#include "core/PluginHost.h"
#include "core/PluginPresets.h"
#include "fx/NativeInserts.h"
#include "fx/DubUnit.h"
#include "ChromaHost.h"
#include "PMPanel.h"
#include "VSPanel.h"
#include "core/PitchDetect.h"
#include "seq/PolyMemorySynth.h"
#include "ui/xtraker/XtrakerSession.h"
#include "core/XtrakerEngine.h"
#include "seq/Sequencer.h"
#include "seq/PluginInstrument.h"
#include "seq/PluginSafety.h"
#include "fx/NativeInstrumentPlugin.h"

using namespace juce;
using namespace syntri;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::cout << (ok ? "[ OK ] " : "[FAIL] ") << what << std::endl;
    if (! ok) ++failures;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    if (argc > 1 && String (argv[1]) == PluginHost::scanArg)
    {
        StringArray a;
        for (int i = 2; i < argc; ++i) a.add (String (CharPointer_UTF8 (argv[i])));
        if (a[0] == "HANG") { Thread::sleep (60000); return 0; } // simula un plugin que se cuelga
        return PluginHost::runScanChild (a);
    }
    if (argc > 4 && String (argv[1]) == "maquina")
    {
        // SyntriHostTests maquina <segundos de arranque> <ruta .vst3> <archivo de estado>: carga la maquina como lo hace Crear, espera, toca y mide.
        // Si el archivo de estado existe lo abre antes (proyecto guardado); si no, lo escribe.
        AudioPluginFormatManager fm; fm.addFormat (new VST3PluginFormat());
        const File f (File::getCurrentWorkingDirectory().getChildFile (String (CharPointer_UTF8 (argv[3])))), keep (File::getCurrentWorkingDirectory().getChildFile (String (argv[4])));
        OwnedArray<PluginDescription> d; for (auto* x : fm.getFormats()) x->findAllTypesForFile (d, f.getFullPathName());
        if (d.isEmpty() || ! d[0]->isInstrument) { std::cout << "MAL   " << f.getFileName() << ": no se puede leer como instrumento" << std::endl; return 1; }
        String err; auto in = fm.createPluginInstance (*d[0], 48000, 512, err);
        if (in == nullptr) { std::cout << "MAL   " << err << std::endl; return 1; }
        in->prepareToPlay (48000, 512);      // con las salidas que trae puestas, como en Crear
        MemoryBlock mb; const bool reopened = keep.loadFileAsData (mb) && mb.getSize() > 0;
        if (reopened) in->setStateInformation (mb.getData(), (int) mb.getSize());
        std::atomic<float> loudest { 0 }, any { 0 };
        const int boot = String (argv[2]).getIntValue() * 48000 / 512;
        std::thread audio ([&] {
            AudioBuffer<float> b (jmax (2, in->getTotalNumInputChannels(), in->getTotalNumOutputChannels()), 512);
            const double t0 = Time::getMillisecondCounterHiRes();
            for (int i = 0; i < boot + 280; ++i)
            {
                MidiBuffer m; b.clear();
                for (int k = 0; k < 4; ++k) { const int n = k == 0 ? 36 : 48 + k * 4; for (int c : { 1, 10 }) { if (i == boot + k * 60) m.addEvent (MidiMessage::noteOn (c, n, (uint8) 110), 0); if (i == boot + k * 60 + 40) m.addEvent (MidiMessage::noteOff (c, n), 0); } }
                in->processBlock (b, m);
                if (i > boot) { loudest = jmax (loudest.load(), b.getMagnitude (0, 0, 512)); any = jmax (any.load(), b.getMagnitude (0, 512)); }
                if (const double ahead = i * 512 * 1000.0 / 48000 - (Time::getMillisecondCounterHiRes() - t0); ahead > 2) Thread::sleep ((int) ahead);
            }
            MessageManager::getInstance()->stopDispatchLoop();
        });
        MessageManager::getInstance()->runDispatchLoop();
        audio.join();
        if (! reopened) { in->getStateInformation (mb); keep.replaceWithData (mb.getData(), mb.getSize()); }
        const bool ok = loudest.load() > 0.01f && mb.getSize() > 0;
        std::cout << (ok ? "bien  " : "MAL   ") << d[0]->name << (reopened ? "  proyecto abierto, suena " : "  suena ") << String (loudest.load(), 3) << " (todas sus salidas " << String (any.load(), 3) << ", " << in->getTotalNumOutputChannels() << " canales), estado " << (int) mb.getSize() << " bytes" << std::endl;
        in->releaseResources(); in = nullptr;
        return ok ? 0 : 1;
    }
    if (argc < 2) { std::cout << "uso: SyntriHostTests <ruta al .vst3>" << std::endl; return 2; }
    const File pluginFile (File::getCurrentWorkingDirectory().getChildFile (String (CharPointer_UTF8 (argv[1]))));

    PropertiesFile::Options o;
    o.applicationName = "SyntriHostTests";
    o.filenameSuffix = ".settings";
    o.folderName = "SyntriHostTests";
    PropertiesFile props (o);
    PluginHost host (props);
    check (host.getFormatNames().contains ("VST3"), "Formato VST3 disponible");
    {
        // proteccion: un fallo dentro del plugin no cierra la aplicacion; el plugin queda desactivado
        const bool caught = ! syntri::pluginsafety::guarded ([] { throw std::runtime_error ("fallo del plugin"); });
        check (caught && syntri::pluginsafety::guarded ([] {}), "Proteccion: un fallo dentro de un plugin se captura");
        PluginDescription bad;
        bad.name = "Plugin Roto"; bad.fileOrIdentifier = "/no/existe/Roto.vst3"; bad.pluginFormatName = "VST3";
        host.disable (bad, "prueba");
        String err;
        const bool blocked = host.isDisabled (bad) && host.create (bad, 44100.0, 512, err) == nullptr && err.contains ("desactivado");
        host.enableAllDisabled();
        check (blocked && ! host.isDisabled (bad), "Proteccion: plugin que fallo queda desactivado y se puede reactivar");
        {
            syntri::pluginsafety::Marker mk ("cargar", bad);   // simula un cierre durante la carga
            props.getFile().getSiblingFile ("PluginEnUso.txt").copyFileTo (props.getFile().getSiblingFile ("copia.txt"));
        }
        props.getFile().getSiblingFile ("copia.txt").moveFileTo (props.getFile().getSiblingFile ("PluginEnUso.txt"));
        const auto msg = host.checkPreviousCrash();
        check (msg.contains ("Plugin Roto") && host.isDisabled (bad), "Proteccion: tras un cierre se sabe que plugin fue y se desactiva");
        host.enableAllDisabled();
    }

    OwnedArray<PluginDescription> found;
    for (auto* f : host.formats.getFormats())
        if (f->getName() == "VST3")
            host.known.scanAndAddFile (pluginFile.getFullPathName(), true, found, *f);
    check (found.size() == 1, "Escaneo encuentra el plugin (" + String (found.size()) + ") en " + pluginFile.getFullPathName());
    if (found.isEmpty()) return 1;

    {   // Instrumento VST3 externo en un canal del rack: suena con notas del patron y en vivo
        const File synthFile (pluginFile.getFullPathName().replace ("SyntriTestGain", "SyntriTestSynth"));
        OwnedArray<PluginDescription> sd;
        for (auto* f : host.formats.getFormats())
            if (f->getName() == "VST3") host.known.scanAndAddFile (synthFile.getFullPathName(), true, sd, *f);
        check (sd.size() == 1 && sd[0]->isInstrument, "VSTi de prueba encontrado como instrumento (" + synthFile.getFileName() + ")");
        if (sd.size() == 1)
        {
            for (int block : { 512, 128, 1024 })
            {
                String e2;
                auto inst = host.create (*sd[0], 44100.0, block, e2);
                check (inst != nullptr, "Crear VSTi " + e2);
                if (inst == nullptr) break;
                seq::SequencerEngine eng;
                eng.prepare (44100.0, block);
                const int ch = eng.addInstrument (std::make_unique<seq::PluginInstrument> (std::move (inst)));
                eng.ensureTracks();
                auto& sq = eng.edit()[0];
                seq::Note n;
                n.tick = 0; n.length = 96; n.note = 69; n.velocity = 100; n.id = eng.nextNoteId();
                sq.tracks[(size_t) ch].notes.push_back (n);
                eng.commit();
                eng.setTempo (120.0);
                eng.start (0, false);
                AudioBuffer<float> out (2, block);
                float peak = 0;
                for (int k = 0; k < 20; ++k) { out.clear(); eng.renderBlock (out, block, 0); peak = jmax (peak, out.getMagnitude (0, block)); }
                eng.stop();
                check (peak > 0.05f, "VSTi externo suena desde el patron (bloque " + String (block) + ", pico " + String (peak, 3) + ")");
                // en vivo (teclado / MPK) con el canal seleccionado
                eng.selectedChannel = ch;
                eng.keyInput (60, 100);
                float live = 0;
                for (int k = 0; k < 10; ++k) { out.clear(); eng.renderBlock (out, block, 0); live = jmax (live, out.getMagnitude (0, block)); }
                eng.keyInput (60, 0);
                check (live > 0.05f, "VSTi externo suena en vivo (bloque " + String (block) + ")");
            }
        }
    }

    {   // Pistas MIDI de la multipista: instrumento (VSTi o sinte nativo) + efecto en el rack, notas del clip y en vivo
        PluginDescription vsti;
        for (auto& t : host.known.getTypes()) if (t.isInstrument && t.name == "SyntriTestSynth") vsti = t;
        PluginDescription fm;
        const auto natives = fx::nativeInstrumentDescriptions();
        for (auto& d : natives) if (d.fileOrIdentifier.endsWith (":fm4")) fm = d;
        check (natives.size() >= 20 && fm.isInstrument, "Instrumentos nativos para pistas MIDI: " + String (natives.size()));
        int idx = 0;
        for (auto* desc : { &vsti, &fm })
        {
            ++idx;
            if (desc->name.isEmpty()) { check (false, "Descripcion del instrumento " + String (idx)); continue; }
            PluginRack r (host, "MIDI");
            r.prepare (44100.0, 512);
            String e3;
            const bool okInst = r.add (*desc, e3);
            const bool okFx = r.add (*found[0], e3);   // efecto VST3 despues del instrumento
            check (okInst && okFx && r.hasInstrument(), desc->name + ": instrumento + efecto VST3 en el rack de la pista " + e3);
            AudioBuffer<float> io (2, 512);
            MidiBuffer notes;
            notes.addEvent (MidiMessage::noteOn (1, 69, (uint8) 100), 10);
            float peak = 0;
            for (int k = 0; k < 12; ++k)
            {
                io.clear();
                r.processWithMidi (io, 512, k == 0 ? notes : MidiBuffer());
                peak = jmax (peak, io.getMagnitude (0, 512));
            }
            MidiBuffer stop;
            stop.addEvent (MidiMessage::allNotesOff (1), 0);
            float tail = 0;
            io.clear(); r.processWithMidi (io, 512, stop);
            for (int k = 0; k < 400; ++k) { io.clear(); r.processWithMidi (io, 512, {}); }
            tail = io.getMagnitude (0, 512);
            check (peak > 0.02f && tail < 1.0e-3f, desc->name + ": suena con las notas del clip y calla al parar (pico " + String (peak, 3) + ", cola " + String (tail, 5) + ")");
            // en vivo: el controlador toca la pista seleccionada
            host.midiTarget = &r;
            host.midi.reset (44100.0);
            auto on = MidiMessage::noteOn (1, 64, (uint8) 110);
            on.setTimeStamp (Time::getMillisecondCounterHiRes() * 0.001);
            host.midi.addMessageToQueue (on);
            float live = 0;
            for (int k = 0; k < 10; ++k) { io.clear(); r.processWithMidi (io, 512, {}); live = jmax (live, io.getMagnitude (0, 512)); }
            host.midiTarget = nullptr;
            check (live > 0.02f, desc->name + ": suena en vivo desde el teclado USB (pico " + String (live, 3) + ")");
            // estado del rack (instrumento con su sonido) se guarda y vuelve
            if (auto* pl = dynamic_cast<fx::NativeInstrumentPlugin*> (r.getPlugin (0)))
            {
                pl->getInstrument().applyPreset (pl->getInstrument().getPresets().back().name);
                const auto want = pl->getInstrument().presetName;
                const float v3 = pl->getInstrument().get (3);
                StringArray errs;
                PluginRack r2 (host, "MIDI2");
                r2.prepare (44100.0, 512);
                r2.fromString (r.toString(), errs);
                auto* p2 = dynamic_cast<fx::NativeInstrumentPlugin*> (r2.getPlugin (0));
                check (errs.isEmpty() && p2 != nullptr && p2->getInstrument().presetName == want && std::abs (p2->getInstrument().get (3) - v3) < 1e-5f,
                       "Sinte nativo: el preset y los parametros vuelven al abrir el proyecto (" + want + ")");
                // automatizacion por parametro del host
                int cont = 0;
                while (cont < pl->getInstrument().numParams() && ! pl->getInstrument().getParamInfo()[(size_t) cont].choices.isEmpty()) ++cont;
                auto* hp = pl->getHostedParameter (cont);
                if (hp != nullptr) hp->setValue (0.25f);
                check (hp != nullptr && std::abs (hp->getValue() - 0.25f) < 0.02f, "Sinte nativo: parametros automatizables desde el rack");
            }
        }
    }

    {   // Escaneo fuera de proceso: encuentra el plugin y mata a uno colgado sin atascarse
        const auto exe = File::getSpecialLocation (File::currentExecutableFile);
        OwnedArray<PluginDescription> viaChild;
        const bool ok = PluginHost::scanInChildProcess (exe, "VST3", pluginFile.getFullPathName(), viaChild, 30000);
        check (ok && viaChild.size() == 1 && viaChild[0]->name == found[0]->name, "Escaneo en proceso hijo encuentra el plugin");
        OwnedArray<PluginDescription> none;
        const auto t0 = Time::getMillisecondCounter();
        const bool hung = PluginHost::scanInChildProcess (exe, "HANG", "x", none, 1000);
        const auto dt = Time::getMillisecondCounter() - t0;
        check (! hung && none.isEmpty() && dt < 8000, "Plugin colgado se descarta por tiempo (" + String (dt) + " ms)");
        OwnedArray<PluginDescription> bad;
        check (! PluginHost::scanInChildProcess (exe, "VST3", "/no/existe.vst3", bad, 10000) && bad.isEmpty(), "Archivo invalido no bloquea el escaneo");
    }

    PluginRack rack (host, "test");
    rack.prepare (44100.0, 512);
    String err;
    check (rack.add (*found[0], err), "Cargar el plugin en el rack " + err);
    check (! rack.isEmpty() && rack.getSlotName (0) == "SyntriTestGain", "Nombre del plugin en el rack");

    // Proceso fuera de linea: ganancia 0.5 y latencia de 64 muestras compensada
    AudioBuffer<float> b (2, 44100);
    for (int i = 0; i < b.getNumSamples(); ++i)
        for (int ch = 0; ch < 2; ++ch)
            b.setSample (ch, i, (float) std::sin (0.01 * i));
    AudioBuffer<float> orig (b);
    check (rack.processOffline (b, 44100.0, nullptr), "Proceso fuera de linea");
    float maxErr = 0.0f;
    for (int i = 0; i < b.getNumSamples(); ++i)
        maxErr = jmax (maxErr, std::abs (b.getSample (0, i) - orig.getSample (0, i) * 0.5f));
    check (maxErr < 1.0e-5f, "Ganancia aplicada y latencia compensada (error " + String (maxErr, 8) + ")");

    // Proceso en tiempo real (bloques del dispositivo)
    AudioBuffer<float> rt (2, 512);
    rt.clear();
    rt.setSample (0, 0, 1.0f);
    rack.process (rt, 512);
    check (std::abs (rt.getSample (0, 64) - 0.5f) < 1.0e-6f, "Proceso en tiempo real (impulso retrasado 64 muestras a -6 dB)");

    // Bypass
    rack.setBypassed (0, true);
    check (rack.isEmpty(), "Bypass desactiva el rack");
    rack.setBypassed (0, false);

    // Estado serializado -> nuevo rack
    const auto state = rack.toString();
    PluginRack rack2 (host, "copia");
    rack2.prepare (44100.0, 512);
    StringArray errors;
    rack2.fromString (state, errors);
    check (errors.isEmpty() && rack2.size() == 1, "Restaurar rack desde su estado " + errors.joinIntoString (";"));
    AudioBuffer<float> rt2 (2, 512);
    rt2.clear();
    rt2.setSample (0, 0, 1.0f);
    rack2.process (rt2, 512);
    check (std::abs (rt2.getSample (0, 64) - 0.5f) < 1.0e-6f, "El rack restaurado procesa igual (estado del parametro conservado)");

    // Presets propios de un VST3: guardar el estado, cambiarlo y volver a cargarlo
    {
        auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("syntri-plugpresets-" + String::toHexString (Random::getSystemRandom().nextInt64()));
        PluginPresets::rootOverride() = dir;
        auto* pl = rack.getPlugin (0);
        auto& params = pl->getParameters();
        const float orig = params.isEmpty() ? 0.0f : params[0]->getValue();
        const bool saved = PluginPresets::save (*pl, "Mi ganancia");
        if (! params.isEmpty()) params[0]->setValueNotifyingHost (orig > 0.5f ? 0.1f : 0.9f);
        const bool loaded = PluginPresets::load (*pl, "Mi ganancia");
        const bool restored = params.isEmpty() || std::abs (params[0]->getValue() - orig) < 1.0e-4f;
        check (saved && loaded && restored && PluginPresets::list (*pl).contains ("Mi ganancia") && PluginPresets::remove (*pl, "Mi ganancia"),
               "Presets propios de un VST3: guardar, cargar (estado restaurado) y borrar");
        PluginPresets::rootOverride() = File();
        dir.deleteRecursively();
    }

    rack.closeEditors();

    // ---- Inserts nativos en tiempo real
    {
        const auto descs = fx::nativeInsertDescriptions();
        check (descs.size() == 20, "Inserts nativos disponibles: " + String (descs.size()));
        bool allOk = true;
        for (auto& d : descs)
        {
            PluginRack r (host, "nativo");
            r.prepare (44100.0, 512);
            String e;
            if (! r.add (d, e)) { allOk = false; continue; }
            AudioBuffer<float> b (2, 512);
            Random rnd (3);
            for (int blk = 0; blk < 20; ++blk)
            {
                for (int i = 0; i < 512; ++i) for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, (rnd.nextFloat() * 2 - 1) * 0.5f);
                r.process (b, 512);
            }
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 512; ++i)
                    allOk = allOk && std::isfinite (b.getSample (ch, i)) && std::abs (b.getSample (ch, i)) < 4.0f;
            // ida y vuelta de estado dentro de un rack
            PluginRack r2 (host, "copia");
            StringArray errs;
            r2.fromString (r.toString(), errs);
            allOk = allOk && errs.isEmpty() && r2.size() == 1;
        }
        check (allOk, "Todos los inserts nativos procesan audio estable y guardan su estado");

        auto measure = [&] (const String& id, const fx::InsertPreset* preset, float inLevel) {
            PluginDescription d;
            for (auto& x : descs) if (x.fileOrIdentifier == "native:" + id) d = x;
            PluginRack r (host, id);
            r.prepare (44100.0, 512);
            String e;
            r.add (d, e);
            if (preset != nullptr) fx::applyInsertPreset (*r.getPlugin (0), *preset);
            AudioBuffer<float> b (2, 512);
            float pk = 0;
            for (int blk = 0; blk < 120; ++blk)
            {
                for (int i = 0; i < 512; ++i) for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, inLevel * (float) std::sin (0.0712 * (blk * 512 + i)));
                r.process (b, 512);
                if (blk > 80) pk = jmax (pk, b.getMagnitude (0, 0, 512));
            }
            return Decibels::gainToDecibels (pk);
        };
        auto measureF = [&] (const String& id, const fx::InsertPreset& preset, float inLevel, double hz, int blocks, bool silenceAfter, float* tailOut) {
            PluginDescription d;
            for (auto& x : descs) if (x.fileOrIdentifier == "native:" + id) d = x;
            PluginRack r (host, id);
            r.prepare (44100.0, 512);
            String e;
            r.add (d, e);
            fx::applyInsertPreset (*r.getPlugin (0), preset);
            AudioBuffer<float> b (2, 512);
            float pk = 0, tl = 0;
            bool finite = true;
            for (int blk = 0; blk < blocks; ++blk)
            {
                const bool on = ! silenceAfter || blk < blocks / 2;
                for (int i = 0; i < 512; ++i) for (int ch = 0; ch < 2; ++ch)
                    b.setSample (ch, i, on ? inLevel * (float) std::sin (MathConstants<double>::twoPi * hz * (blk * 512 + i) / 44100.0) : 0.0f);
                r.process (b, 512);
                for (int i = 0; i < 512; ++i) finite = finite && std::isfinite (b.getSample (0, i));
                if (on && blk > blocks / 4) pk = jmax (pk, b.getMagnitude (0, 0, 512));
                if (! on && blk == blocks / 2 + 4) tl = b.getMagnitude (0, 0, 512);
            }
            if (tailOut != nullptr) *tailOut = tl;
            return finite ? Decibels::gainToDecibels (pk, -200.0f) : 999.0f;
        };
        {
            fx::InsertPreset o { "t", { { "peak", 70 }, { "gain", 0 }, { "mode", 0 }, { "mix", 100 } } };
            const float loud = measureF ("opto3a", o, 0.9f, 500, 160, false, nullptr) - Decibels::gainToDecibels (0.9f);
            const float quiet = measureF ("opto3a", o, 0.02f, 500, 160, false, nullptr) - Decibels::gainToDecibels (0.02f);
            check (loud < quiet - 4.0f && loud > -40.0f, "Opto 3A comprime mas la senal fuerte (" + String (loud, 1) + " dB) que la debil (" + String (quiet, 1) + " dB)");
            fx::InsertPreset hp { "t", { { "hp", 100 }, { "hpslope", 4 } } };
            const float at50 = measureF ("precfilter", hp, 0.5f, 50, 120, false, nullptr) - Decibels::gainToDecibels (0.5f);
            const float at100 = measureF ("precfilter", hp, 0.5f, 100, 120, false, nullptr) - Decibels::gainToDecibels (0.5f);
            const float at1k = measureF ("precfilter", hp, 0.5f, 1000, 120, false, nullptr) - Decibels::gainToDecibels (0.5f);
            check (std::abs (at100 + 3.0f) < 0.6f && std::abs (at50 + 24.1f) < 1.5f && std::abs (at1k) < 0.2f,
                   "Filtro preciso: paso alto 100 Hz 24 dB/oct (-3 dB a 100 Hz: " + String (at100, 2) + ", 50 Hz: " + String (at50, 1) + ", 1 kHz: " + String (at1k, 2) + ")");
            fx::InsertPreset hp3 { "t", { { "hp", 100 }, { "hpslope", 3 } } };
            const float odd100 = measureF ("precfilter", hp3, 0.5f, 100, 120, false, nullptr) - Decibels::gainToDecibels (0.5f);
            check (std::abs (odd100 + 3.0f) < 0.6f, "Filtro preciso: 18 dB/oct tambien -3 dB en la frecuencia (" + String (odd100, 2) + ")");
            for (auto id : { "nanoverb", "machinefx" })
            {
                float tail = 0;
                fx::InsertPreset rv { "t", { { "mix", 100 } } };
                const float lv = measureF (id, rv, 0.5f, 440, 200, true, &tail);
                check (lv < 50.0f && tail > 0.001f, String ("Reverb ") + id + ": suena y deja cola (" + String (tail, 4) + ")");
            }
            for (auto pr : fx::insertPresets ("nanoverb")) { (void) pr; }
            fx::InsertPreset lf { "t", { { "type", 6 }, { "noise", 50 }, { "wow", 50 } } };
            const float lfDb = measureF ("lofi404", lf, 0.5f, 440, 120, false, nullptr);
            check (lfDb < 20.0f && lfDb > -30.0f, "Lo-Fi 404 procesa con nivel sano (" + String (lfDb, 1) + " dB)");
            bool allProgs = true;
            for (int prog = 0; prog < 16; ++prog)
            {
                fx::InsertPreset np { "t", { { "prog", (float) prog }, { "mix", 100 }, { "adjust", 10 } } };
                float tail = 0;
                const float lv = measureF ("nanoverb", np, 0.5f, 440, 60, true, &tail);
                if (! (lv < 20.0f && lv > -80.0f)) { allProgs = false; std::cout << "  programa " << prog << ": " << lv << " dB" << std::endl; }
            }
            check (allProgs, "Nano Verb: los 16 programas suenan sin desbordes");
        }
        {
            // DUBWISE U-1: generadores, eco con LOOP (congela) y CUT (silencia)
            PluginDescription dd; dd.fileOrIdentifier = "native:dubunit";
            auto inst = fx::createNativeInsert (dd);
            auto* du = dynamic_cast<fx::DubUnit*> (inst.get());
            bool ok = du != nullptr;
            String detail;
            if (ok)
            {
                du->prepareToPlay (44100.0, 512);
                AudioBuffer<float> b (2, 512);
                MidiBuffer mb;
                auto run = [&] (int blocks) { float pk = 0; for (int k = 0; k < blocks; ++k) { b.clear(); du->processBlock (b, mb); pk = jmax (pk, b.getMagnitude (0, 0, 512)); for (int i = 0; i < 512; ++i) if (! std::isfinite (b.getSample (0, i))) pk = 99; } return pk; };
                float genPk[4];
                for (int gI = 0; gI < 4; ++gI)
                {
                    du->trigger[(size_t) gI] = true;
                    genPk[gI] = run (40);
                    du->trigger[(size_t) gI] = false;
                    run (300);   // deja vaciar el eco
                    detail << String (genPk[gI], 3) << " ";
                }
                const float silent = run (10);
                // LOOP: tras disparar, la repeticion sigue sin entrada; CUT la corta
                du->trigger[0] = true; run (20); du->trigger[0] = false;
                du->loop = true;
                run (200);
                const float looped = run (40);
                du->loop = false; du->cut = true;
                const float cutLvl = run (10);
                du->cut = false;
                detail << "| loop " << String (looped, 3) << " cut " << String (cutLvl, 4) << " sil " << String (silent, 4);
                ok = genPk[0] > 0.05f && genPk[1] > 0.05f && genPk[2] > 0.05f && genPk[3] > 0.05f && genPk[0] < 2.0f && looped > 0.01f && cutLvl < 1.0e-4f
                     && fx::insertPresets ("dubunit").size() >= 5;
            }
            check (ok, "DUBWISE U-1: 4 generadores suenan, LOOP congela el eco y CUT lo silencia (" + detail + ")");
        }
        {
            // XTRAKER: mesa de stems (paneo de potencia constante, mute/solo), sesion guardada y motor
            const auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("xs_xtk_test");
            dir.deleteRecursively();
            dir.createDirectory();
            AudioBuffer<float> a (2, 44100), b (2, 44100);
            for (int i = 0; i < 44100; ++i) { a.setSample (0, i, 0.5f); a.setSample (1, i, 0.5f); b.setSample (0, i, 0.25f); b.setSample (1, i, 0.25f); }
            xtk::writeWav32 (dir.getChildFile ("a.wav"), a, 44100.0);
            xtk::writeWav32 (dir.getChildFile ("b.wav"), b, 44100.0);
            xtk::Session ses;
            ses.dir = dir;
            ses.songName = "prueba";
            ses.duration = 1.0;
            for (auto [id, f] : { std::pair<const char*, const char*> { "drums", "a.wav" }, { "bass", "b.wav" } })
            {
                xtk::Stem st;
                st.id = id; st.name = id; st.kind = "mono";
                st.original = st.current = dir.getChildFile (f);
                st.colour = xtk::Session::colourFor (id, 0);
                ses.stems.push_back (st);
            }
            ses.stems[1].pan = 1.0f;     // todo a la derecha
            ses.stems[0].fx = var (Array<var> { var (new DynamicObject()) });
            const bool saved = ses.save();
            xtk::Session back;
            const bool loaded = xtk::Session::load (dir, back);
            xtk::StemPlayer pl;
            pl.load (back, 48000.0);    // remuestreo a la frecuencia del dispositivo
            pl.play();
            AudioBuffer<float> out (2, 512);
            out.clear();
            pl.addTo (out, 512, 48000.0);
            const float l = out.getSample (0, 300), r = out.getSample (1, 300);
            // drums al centro: 0.5 por canal; bajo a la derecha: 0.25 * sqrt2 en R
            const bool mixOk = std::abs (l - 0.5f) < 0.01f && std::abs (r - (0.5f + 0.25f * MathConstants<float>::sqrt2)) < 0.01f;
            back.stems[0].solo = true;
            pl.syncMix (back);
            out.clear();
            pl.addTo (out, 512, 48000.0);
            const bool soloOk = std::abs (out.getSample (1, 300) - 0.5f) < 0.01f;
            check (saved && loaded && back.stems.size() == 2 && std::abs (back.stems[1].pan - 1.0f) < 1e-4f && mixOk && soloOk
                       && std::abs (pl.lengthSeconds() - 1.0) < 0.01,
                   "XTRAKER: sesion guardada y mesa en tiempo real (paneo, solo, remuestreo) L=" + String (l, 3) + " R=" + String (r, 3));
            // motor real (solo si hay un motor de desarrollo configurado)
            if (SystemStats::getEnvironmentVariable ("XTRAKER_PYTHON", {}).isNotEmpty())
            {
                auto& eng = xtk::Engine::get();
                String err;
                const auto pong = eng.callSync ("ping", {}, 240000, err);
                auto* hp = new DynamicObject();
                hp->setProperty ("path", dir.getChildFile ("a.wav").getFullPathName());
                const auto hits = eng.callSync ("xs.hits", var (hp), 60000, err);
                check ((bool) pong["pong"] && hits["hits"].isArray(), "XTRAKER: motor (ping y deteccion de golpes) " + err);
                eng.stop();
            }
            dir.deleteRecursively();
        }
        fx::InsertPreset lim { "t", { { "input", 12 }, { "ceiling", -1 }, { "release", 80 } } };
        const float limDb = measure ("limiter", &lim, 0.9f);
        check (limDb <= -0.99f && limDb > -2.0f, "Limitador nativo: +12 dB de entrada no superan el techo de -1 dB (" + String (limDb, 2) + " dB)");
        fx::InsertPreset comp { "t", { { "thresh", -20 }, { "ratio", 4 }, { "attack", 1 }, { "release", 50 }, { "knee", 0 }, { "makeup", 0 }, { "mix", 100 } } };
        const float compDb = measure ("comp", &comp, Decibels::decibelsToGain (-6.0f));
        check (std::abs (compDb + 16.5f) < 1.0f, "Compresor nativo 4:1 a -20 dB: -6 dB -> " + String (compDb, 2) + " dB (esperado -16.5)");
        fx::InsertPreset eq { "t", { { "m1Freq", 491 }, { "m1Gain", 12 }, { "m1Q", 1 } } };
        const float eqDb = measure ("eq", &eq, 0.1f) - Decibels::gainToDecibels (0.1f);
        check (std::abs (eqDb - 12.0f) < 1.0f, "EQ de canal nativo: +12 dB a 491 Hz -> " + String (eqDb, 2) + " dB");
        fx::InsertPreset peq { "t", { { "b1on", 1 }, { "b1type", 0 }, { "b1freq", 500 }, { "b1gain", 12 }, { "b1q", 1 } } };
        const float peqDb = measure ("proeq", &peq, 0.1f) - Decibels::gainToDecibels (0.1f);
        check (std::abs (peqDb - 12.0f) < 0.5f, "EQ Pro: campana +12 dB a 500 Hz -> " + String (peqDb, 2) + " dB");
        fx::InsertPreset hpf { "t", { { "b1on", 1 }, { "b1type", 3 }, { "b1freq", 2000 }, { "b1slope", 3 }, { "b1q", 0.707f } } };
        const float hpfDb = measure ("proeq", &hpf, 0.5f) - Decibels::gainToDecibels (0.5f);
        check (hpfDb < -60.0f, "EQ Pro: paso alto 48 dB/oct a 2 kHz atenua 500 Hz (" + String (hpfDb, 1) + " dB)");
        fx::InsertPreset flat { "t", { { "m1ratio", 1 }, { "m2ratio", 1 }, { "m3ratio", 1 } } };
        const float mbDb = measure ("mbcomp", &flat, 0.3f) - Decibels::gainToDecibels (0.3f);
        check (std::abs (mbDb) < 0.3f, "Multibanda con relacion 1:1 es transparente (" + String (mbDb, 2) + " dB)");
        fx::InsertPreset mbc { "t", { { "x1", 150 }, { "x2", 3000 }, { "m2thr", -30 }, { "m2ratio", 10 }, { "m1ratio", 1 }, { "m3ratio", 1 } } };
        const float mbcDb = measure ("mbcomp", &mbc, 0.5f);
        check (mbcDb < -20.0f, "Multibanda: la banda media comprime un tono de 500 Hz (" + String (mbcDb, 1) + " dB)");
    }
    // ---- Efectos de los ESTILOS: los parametros se ajustan por su id (como "comp:thresh=-16,ratio=4")
    {
        int found = 0; bool ok = true; String why;
        auto setById = [&] (juce::AudioPluginInstance& pl, const String& key, float val) {
            for (auto* p : pl.getParameters())
                if (auto* hp = dynamic_cast<juce::AudioPluginInstance::HostedParameter*> (p))
                    if (hp->getParameterID() == key)
                    {
                        const int steps = hp->getNumSteps();
                        hp->setValueNotifyingHost (hp->isDiscrete() && steps > 1 ? jlimit (0.0f, 1.0f, val / (float) (steps - 1)) : hp->getValueForText (String (val)));
                        return hp->isDiscrete() ? hp->getValue() * (float) (steps - 1) : hp->getText (hp->getValue(), 32).getFloatValue();
                    }
            return -9999.0f;
        };
        for (auto [id, key, val] : { std::tuple<const char*, const char*, float> { "comp", "thresh", -16.0f }, { "comp", "ratio", 4.0f }, { "reverb", "room", 35.0f },
                                     { "delay", "timeL", 375.0f }, { "eq", "m1Gain", -3.0f }, { "saturation", "model", 1.0f }, { "preamp", "drive", 20.0f } })
            for (auto& d : fx::nativeInsertDescriptions())
                if (d.fileOrIdentifier == String ("native:") + id)
                {
                    auto inst = fx::createNativeInsert (d);
                    const float got = inst != nullptr ? setById (*inst, key, val) : -9999.0f;
                    if (std::abs (got - val) < 0.05f * jmax (1.0f, std::abs (val))) ++found;
                    else { ok = false; why << id << ":" << key << "=" << got << " "; }
                }
        check (ok && found == 7, "Efectos de los estilos: parametros ajustados por id (" + String (found) + "/7) " + why);
    }

    // ---- Consola RETRACKER: automatizacion grabada y su render
    {
        using namespace syntri::rtui;
        ConsoleModel M;
        ConsoleChannel c; c.role = "bass"; c.name = "Bajo"; c.s = syntri::rtc::ChannelSettings::defaultsFor ("bass");
        M.ch.push_back (c);
        auto snap = autoSnapshot (M);
        const bool hasVol = snap.count ("c:bass:vol") > 0 && snap.count ("m:vol") > 0 && snap.count ("g:0:vol") > 0;
        // el fader baja a -60 dB al segundo 1
        M.autoEv.push_back ({ 0.0, "c:bass:vol", 0.0 });
        M.autoEv.push_back ({ 1.0, "c:bass:vol", -60.0 });
        auto st = autoStateAt (M.autoEv, 1.5);
        ConsoleModel M2 = M; autoSetValues (M2, st);
        const bool setOk = std::abs (M2.ch[0].s.vol + 60.0f) < 0.01f;
        // guardar / cargar conserva la automatizacion
        ConsoleModel M3; M3.ch = M.ch; M3.fromVar (JSON::parse (JSON::toString (M.toVar())));
        const bool saved = M3.autoEv.size() == 2 && std::abs (M3.autoEv[1].t - 1.0) < 1e-9;
        const double sr2 = 44100;
        auto stem = std::make_shared<AudioBuffer<float>> (2, (int) sr2 * 2);
        for (int i = 0; i < stem->getNumSamples(); ++i) { const float v = 0.3f * (float) std::sin (2 * MathConstants<double>::pi * 110 * i / sr2); stem->setSample (0, i, v); stem->setSample (1, i, v); }
        auto out = renderMix (M, { stem }, { false }, sr2, -1, nullptr);
        const float first = out.getRMSLevel (0, (int) (sr2 * 0.3), (int) (sr2 * 0.5)), second = out.getNumSamples() > (int) (sr2 * 1.3) ? out.getRMSLevel (0, (int) (sr2 * 1.3), jmin ((int) (sr2 * 0.5), out.getNumSamples() - (int) (sr2 * 1.3))) : 0.0f;   // el render recorta el silencio final
        check (hasVol && setOk && saved && first > 0.01f && second < first * 0.01f,
               "Consola RETRACKER: automatizacion (instantanea, aplicar, guardar y render: " + String (Decibels::gainToDecibels (first), 1) + " dB -> " + String (Decibels::gainToDecibels (second), 1) + " dB)");
    }

    // ---- RT-8: grabadora de 8 pistas de la consola
    {
        using namespace syntri::rtc;
        const double sr3 = 44100; const int blk = 512;
        Console con; con.prepare (sr3, blk); con.setNumChannels (1);
        auto cs = ChannelSettings::defaultsFor ("bass"); con.setChannel (0, cs); con.setMaster (MasterSettings());
        TapeMachine tm; tm.prepare (sr3, blk);
        const int64 len = (int64) sr3 * 2;
        tm.setLength (len);
        TapeSettings ts; ts.src = { "ch:bass", "stL", "", "", "", "", "", "" }; ts.arm = { 1, 1, 0, 0, 0, 0, 0, 0 };
        ts.autoRec = true; ts.locs = { 0.5, 1.5, -1, -1 };   // pinchado entre 0,5 s y 1,5 s
        ts.digital = true;   // DIGITAL IN: sin la etapa analogica, para comparar exacto
        tm.setSettings (ts, { "bass" });
        tm.ensureTrack (0); tm.ensureTrack (1);
        con.tape = &tm;
        tm.rec = true;
        con.snapNextBlock();
        AudioBuffer<float> in (2, blk), out (2, blk);
        std::vector<float> mix ((size_t) len);
        for (int64 p0 = 0; p0 + blk <= len; p0 += blk)
        {
            for (int i = 0; i < blk; ++i) { const float v = 0.25f * (float) std::sin (2 * MathConstants<double>::pi * 220 * (p0 + i) / sr3); in.setSample (0, i, v); in.setSample (1, i, v); }
            const float* l[1] = { in.getReadPointer (0) }; const float* r[1] = { in.getReadPointer (1) }; bool mono[1] = { false };
            tm.setBlockPosition (p0, true);
            con.process (l, r, mono, blk, out.getWritePointer (0), out.getWritePointer (1));
            for (int i = 0; i < blk; ++i) mix[(size_t) (p0 + i)] = out.getSample (0, i);
        }
        con.tape = nullptr;
        const auto& t0 = tm.track (0); const auto& t1 = tm.track (1);
        auto rmsRange = [] (const std::vector<float>& v, int64 a, int64 b) { double s2 = 0; for (int64 i = a; i < b; ++i) s2 += (double) v[(size_t) i] * v[(size_t) i]; return std::sqrt (s2 / jmax ((int64) 1, b - a)); };
        const double before = rmsRange (t0, 0, (int64) (sr3 * 0.45)), inside = rmsRange (t0, (int64) (sr3 * 0.6), (int64) (sr3 * 1.4)), after = rmsRange (t0, (int64) (sr3 * 1.55), len - blk);
        // la pista del estereo L = salida L de la consola (cuantizada a 20 bits)
        double maxDiff = 0;
        for (int64 i = (int64) (sr3 * 0.6); i < (int64) (sr3 * 1.4); ++i) maxDiff = jmax (maxDiff, (double) std::abs (t1[(size_t) i] - mix[(size_t) i]));
        // 20 bits: los valores son multiplos de 2^-19
        bool q20 = true;
        for (int64 i = (int64) (sr3 * 0.6); i < (int64) (sr3 * 0.6) + 2000; ++i) { const double v = t0[(size_t) i] * 524288.0; q20 = q20 && std::abs (v - std::round (v)) < 1e-3; }
        // MONITOR TAPE: la salida es la cinta
        ts.monitor = "tape"; ts.vol = {}; tm.setSettings (ts, { "bass" }); tm.rec = false;
        con.tape = &tm;
        float monPk = 0;
        for (int64 p0 = (int64) (sr3 * 0.75); p0 < (int64) (sr3 * 0.75) + blk * 20; p0 += blk)
        {
            in.clear();
            const float* l[1] = { in.getReadPointer (0) }; const float* r[1] = { in.getReadPointer (1) }; bool mono[1] = { false };
            tm.setBlockPosition (p0, true);
            con.process (l, r, mono, blk, out.getWritePointer (0), out.getWritePointer (1));
            monPk = jmax (monPk, out.getMagnitude (0, blk));
        }
        con.tape = nullptr;
        const bool ok = before < 1e-6 && after < 1e-6 && inside > 0.05 && maxDiff < 1e-4 && q20 && tm.dirty[0].load() && monPk > 0.05f;
        check (ok, "RT-8: graba un canal y el estereo en su sitio, pincha entre LOCATE 1 y 2, cuantiza a 20 bits y MONITOR TAPE reproduce la cinta ("
                   + String (inside, 3) + " rms, dif " + String (maxDiff, 6) + ", monitor " + String (monPk, 3) + ")");
    }

    // ---- ChromaSuite: 20 efectos, orden, bypass, CAPTURE, GESTURE, headroom y presets
    {
        const double sr = 48000.0; const int blk = 256;
        auto defaults = [] {
            std::vector<float> v;
            for (auto& sp : chroma::paramSpecs()) v.push_back (sp.def);
            for (auto id : { "aOn", "bOn", "cOn", "dOn" }) v[(size_t) chroma::paramIndex (id)] = 0;
            return v;
        };
        auto set = [] (std::vector<float>& v, const char* id, float x) { v[(size_t) chroma::paramIndex (id)] = x; };
        auto signal = [sr] (int i, float amp) {
            const double t = i / sr;
            return amp * (float) (0.6 * std::sin (2 * MathConstants<double>::pi * 220.0 * t) + 0.3 * std::sin (2 * MathConstants<double>::pi * 1330.0 * t)
                                  + 0.1 * std::sin (2 * MathConstants<double>::pi * 87.0 * t));
        };
        // corre el motor sobre la senal; devuelve la salida izquierda completa
        auto run = [&] (chroma::Engine& e, std::vector<float>& v, int samples, float amp, int start, std::function<void (int)> each = {}) {
            std::vector<float> out;
            AudioBuffer<float> b (2, blk);
            for (int pos = 0; pos < samples; pos += blk)
            {
                if (each) each (pos);
                for (int i = 0; i < blk; ++i) { const float x = signal (start + pos + i, amp); b.setSample (0, i, x); b.setSample (1, i, x * 0.9f); }
                e.process (b, v.data());
                for (int i = 0; i < blk; ++i) out.push_back (b.getSample (0, i));
            }
            return out;
        };
        auto rmsDb = [] (const std::vector<float>& x, size_t from) {
            double s = 0; size_t n = 0; for (size_t i = from; i < x.size(); ++i) { s += x[i] * x[i]; ++n; }
            return (float) Decibels::gainToDecibels (std::sqrt (s / jmax ((size_t) 1, n)), -200.0);
        };
        auto finite = [] (const std::vector<float>& x) { for (auto f : x) if (! std::isfinite (f) || std::abs (f) > 8.0f) return false; return true; };

        // 1) los 20 efectos: estables, nivel sano y cambian la senal
        const auto dry = [&] { chroma::Engine e; e.prepare (sr, blk); auto v = defaults(); set (v, "mix", 1); return run (e, v, (int) sr, 0.3f, 0); }();
        const float dryDb = rmsDb (dry, 4800);
        String bad;
        const char* fxId[4] = { "aFx", "bFx", "cFx", "dFx" }; const char* onId[4] = { "aOn", "bOn", "cOn", "dOn" };
        const char* amtId[4] = { "aAmount", "bAmount", "cAmount", "dAmount" };
        for (int m = 0; m < 4; ++m)
            for (int f = 0; f < 5; ++f)
            {
                chroma::Engine e; e.prepare (sr, blk);
                auto v = defaults(); set (v, "mix", 1); set (v, onId[m], 1); set (v, fxId[m], (float) f); set (v, amtId[m], 0.7f);
                if (m == 1) set (v, "bRate", 0.75f);                  // ~3 Hz: varios ciclos dentro de la ventana
                if (m == 1 && f == 4) set (v, "bAmount", 1.0f);   // Pitch: +12 semitonos
                const auto out = run (e, v, (int) (1.5 * sr), 0.3f, 0);
                double diff = 0;
                for (size_t i = 9600; i < dry.size(); ++i) diff += std::abs (out[i] - dry[i]);
                diff /= (double) (dry.size() - 9600);
                const float db = rmsDb (out, 9600);
                if (! finite (out) || db < dryDb - 30 || db > dryDb + 14 || diff < 1.0e-3)
                    bad << chroma::effectNames (m)[f] << " (" << String (db - dryDb, 1) << " dB, dif " << String (diff, 4) << ") ";
            }
        check (bad.isEmpty(), "ChromaSuite: los 20 efectos suenan estables, con nivel sano y transforman la senal " + bad);

        // 2) cambio de efecto sin clics (fundido de 30 ms)
        {
            chroma::Engine e; e.prepare (sr, blk);
            auto v = defaults(); set (v, "mix", 1); set (v, "dOn", 1); set (v, "dFx", 0); set (v, "dAmount", 0.5f);
            const int switchAt = (int) (0.5 * sr) / blk * blk;
            const auto out = run (e, v, (int) sr, 0.3f, 0, [&] (int pos) { if (pos == switchAt) set (v, "dFx", 1); });
            auto maxStep = [&] (size_t a, size_t b) { float m = 0; for (size_t i = a + 1; i < b; ++i) m = jmax (m, std::abs (out[i] - out[i - 1])); return m; };
            const float before = maxStep (12000, (size_t) switchAt), during = maxStep ((size_t) switchAt, (size_t) switchAt + 2400), after = maxStep ((size_t) switchAt + 4800, out.size());
            check (finite (out) && during <= 1.3f * jmax (before, after), "ChromaSuite: cambio de efecto sin clics (salto maximo " + String (during, 4) + " vs " + String (jmax (before, after), 4) + ")");
        }

        // 3) orden de los modulos: 24 permutaciones distintas y el orden cambia el sonido
        {
            std::set<String> labels; for (int i = 0; i < 24; ++i) labels.insert (chroma::orderLabel (i));
            bool idx = true; for (int i = 0; i < 24; ++i) idx = idx && chroma::orderIndexOf (chroma::orderOf (i)) == i;
            auto render = [&] (int order) {
                chroma::Engine e; e.prepare (sr, blk);
                auto v = defaults(); set (v, "mix", 1); set (v, "aOn", 1); set (v, "aFx", 2); set (v, "aAmount", 0.8f);
                set (v, "dOn", 1); set (v, "dFx", 1); set (v, "dAmount", 0.9f); set (v, "order", (float) order);
                return run (e, v, (int) sr, 0.3f, 0);
            };
            const auto ad = render (chroma::orderIndexOf ({ 0, 1, 2, 3 })), da = render (chroma::orderIndexOf ({ 3, 1, 2, 0 }));
            double d = 0; for (size_t i = 9600; i < ad.size(); ++i) d += std::abs (ad[i] - da[i]);
            d /= (double) (ad.size() - 9600);
            check (labels.size() == 24 && idx && d > 1.0e-3, "ChromaSuite: 24 ordenes de modulos y el orden cambia el resultado (dif " + String (d, 4) + ")");
        }

        // 4) bypass: devuelve la senal original exacta
        {
            chroma::Engine e; e.prepare (sr, blk);
            auto v = defaults(); set (v, "mix", 1); set (v, "aOn", 1); set (v, "aFx", 2); set (v, "aAmount", 0.9f); set (v, "bypass", 1);
            const auto out = run (e, v, (int) sr, 0.3f, 0);
            float err = 0; for (size_t i = 24000; i < out.size(); ++i) err = jmax (err, std::abs (out[i] - signal ((int) i, 0.3f)));
            check (err < 1.0e-5f, "ChromaSuite: BYPASS devuelve la senal original (error " + String (err, 7) + ")");
        }

        // 5) CAPTURE: graba 1 s, lo repite en bucle sin entrada y se detiene con fundido
        {
            chroma::Engine e; e.prepare (sr, blk);
            auto v = defaults(); set (v, "mix", 1);
            e.captureButton();
            run (e, v, (int) sr, 0.3f, 0);
            e.captureButton();
            const bool looping = e.captureState() == chroma::Engine::cLooping && std::abs (e.captureSeconds() - 1.0) < 0.02;
            const auto loop = run (e, v, (int) (2 * sr), 0.0f, 0);
            const float loopDb = rmsDb (loop, 0);
            e.captureStop();
            run (e, v, (int) sr, 0.0f, 0);
            const auto silent = run (e, v, (int) (0.5 * sr), 0.0f, 0);
            check (looping && finite (loop) && loopDb > dryDb - 3 && rmsDb (silent, 0) < -90 && e.captureState() == chroma::Engine::cIdle,
                   "ChromaSuite: CAPTURE graba, repite en bucle (" + String (loopDb, 1) + " dB) y se apaga con fundido");
        }

        // 6) GESTURE: graba movimientos de perilla y los repite en bucle
        {
            chroma::Engine e; e.prepare (sr, blk);
            auto v = defaults(); set (v, "syncSource", 1); set (v, "tempo", 120);
            const int ai = chroma::paramIndex ("aAmount");
            e.gestureButton();
            e.gestureTouch (ai, 0.1f);
            run (e, v, (int) sr, 0.1f, 0);
            e.gestureTouch (ai, 0.9f);
            run (e, v, (int) sr, 0.1f, 0);
            e.gestureButton();
            const bool playing = e.gestureState() == chroma::Engine::gPlaying && std::abs (e.gestureLength() - 2.0) < 0.01;
            std::set<int> seen;
            run (e, v, (int) (4 * sr), 0.1f, 0, [&] (int) { seen.insert (roundToInt (e.effective[(size_t) ai].load() * 10)); });
            const auto saved = e.gestureToVar();
            chroma::Engine e2; e2.prepare (sr, blk); e2.gestureFromVar (saved);
            check (playing && seen.count (1) && seen.count (9) && e2.gestureState() == chroma::Engine::gPlaying,
                   "ChromaSuite: GESTURE graba 2 s de movimientos y los repite en bucle");
        }

        // 7) headroom: LED bajo con -30 dBFS, muy alto con -1 dBFS
        {
            chroma::Engine e; e.prepare (sr, blk);
            auto v = defaults();
            run (e, v, (int) sr, 0.03f, 0); const int low = e.headroom.load();
            run (e, v, (int) sr, 0.95f, 0); const int high = e.headroom.load();
            check (low == 0 && high == 3, "ChromaSuite: calibracion de entrada (LED " + String (low) + " -> " + String (high) + ")");
        }

        // 8) presets: 20 de fabrica, 80 posiciones, ida y vuelta en JSON y como insert nativo
        {
            const auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("chroma_presets_test.json");
            chroma::Presets ps; ps.restoreFactory();
            chroma::Preset mine = chroma::Presets::factory()[3]; mine.name = "Prueba"; mine.values["aAmount"] = 0.123f;
            ps.set (79, mine);
            const bool saved = ps.save (tmp);
            chroma::Presets back; back.load (tmp);
            const bool round = back.get (79).has_value() && back.get (79)->name == "Prueba" && std::abs (back.get (79)->values.at ("aAmount") - 0.123f) < 1e-6f
                               && back.get (0).has_value() && back.get (0)->name == "Warm Tape Console" && ! back.get (40).has_value();
            tmp.deleteFile();
            PluginDescription d; for (auto& x : fx::nativeInsertDescriptions()) if (x.fileOrIdentifier == "native:chroma") d = x;
            auto a = fx::createNativeInsert (d), b = fx::createNativeInsert (d);
            auto* ha = dynamic_cast<chroma::Host*> (a.get()); auto* hb = dynamic_cast<chroma::Host*> (b.get());
            bool insertOk = ha != nullptr && hb != nullptr;
            if (insertOk)
            {
                ha->applyPreset (chroma::Presets::factory()[2]);   // Reverse Space Swell
                MemoryBlock mb; a->getStateInformation (mb); b->setStateInformation (mb.getData(), (int) mb.getSize());
                for (int i = 0; i < (int) chroma::paramSpecs().size(); ++i) insertOk = insertOk && std::abs (ha->getReal (i) - hb->getReal (i)) < 1e-3f;
                insertOk = insertOk && hb->currentPresetName == "Reverse Space Swell" && (int) std::round (hb->getReal (chroma::paramIndex ("cFx"))) == 4;
            }
            check (chroma::Presets::factory().size() == 20 && chroma::Presets::total == 80 && saved && round && insertOk,
                   "ChromaSuite: 20 presets de fabrica, 80 posiciones, guardado JSON e insert nativo con estado");
        }
    }

    // ---- PolyMemory: panel (captura si XSTUDIO_PM_SNAPSHOT apunta a un archivo .png)
    {
        struct SnapHost : pm::Host
        {
            seq::PolyMemorySynth syn;
            float getReal (int i) const override { return syn.get (i); }
            void setReal (int i, float v) override { syn.set (i, v); }
            pm::ProgramBank& bank() override { return syn.bank(); }
            void keyboardNote (int n, bool on) override { if (on) syn.noteOn (n, 100); else syn.noteOff (n); }
            void wheels (float, float) override {}
            int activeVoices() const override { return syn.getActiveVoices(); }
        } host;
        host.loadProgram (0);
        pm::Panel panel (host);
        auto img = panel.createComponentSnapshot (panel.getLocalBounds());
        const auto out = SystemStats::getEnvironmentVariable ("XSTUDIO_PM_SNAPSHOT", {});
        if (out.isNotEmpty()) { PNGImageFormat png; FileOutputStream os { File (out) }; os.setPosition (0); os.truncate(); png.writeImageToStream (img, os); }
        check (img.getWidth() == pm::Panel::baseW && host.programName == "Memory Brass" && std::abs (host.getReal (pm::paramIndex ("fA")) - 5.8f) < 1e-4f,
               "PolyMemory: panel completo y programa 00 cargado desde la memoria");
    }

    // ---- VocalStudio Pro: afinacion, latencia, dinamica, puerta, de-esser, referencia, presets, orden, VST3 externo
    {
        const double sr = 48000.0; const int blk = 256;
        auto defaults = [] { std::vector<float> v; for (auto& s : vs::paramSpecs()) v.push_back (s.def); return v; };
        auto allOff = [&] (std::vector<float>& v) { for (int m = 0; m < vs::numModules; ++m) v[(size_t) vs::paramIndex (vs::moduleOnParam (m))] = 0; };
        auto set = [] (std::vector<float>& v, const char* id, float x) { v[(size_t) vs::paramIndex (id)] = x; };
        auto run = [&] (vs::Engine& e, std::vector<float>& v, std::function<float (int)> sig, int len) {
            AudioBuffer<float> out (2, len);
            AudioBuffer<float> b (2, blk);
            for (int pos = 0; pos < len; pos += blk)
            {
                const int n = jmin (blk, len - pos);
                for (int i = 0; i < n; ++i) { const float x = sig (pos + i); b.setSample (0, i, x); b.setSample (1, i, x); }
                AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, n);
                e.process (view, v.data());
                for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, b, c, 0, n);
            }
            return out;
        };
        auto voiceLike = [sr] (double hz, float amp) {
            return [sr, hz, amp] (int i) { const double t = i / sr; double s = 0; for (int h = 1; h <= 8; ++h) s += std::sin (2 * MathConstants<double>::pi * hz * h * t) / h; return (float) (s * amp * 0.5); };
        };
        // 1) afinacion: 452 Hz (desafinado +46 ct) -> 440 cromatica; 285 Hz en Do mayor -> Re (293.7)
        {
            vs::Engine e; e.prepare (sr, blk);
            auto v = defaults(); allOff (v); set (v, "tuneOn", 1); set (v, "tuneSpeed", 0);
            auto a = run (e, v, voiceLike (452.0, 0.3f), (int) sr);
            const double hz1 = syntri::detectPitch (a.getReadPointer (0) + 30000, 4096, sr).hz;
            vs::Engine e2; e2.prepare (sr, blk);
            auto v2 = defaults(); allOff (v2); set (v2, "tuneOn", 1); set (v2, "tuneSpeed", 0); set (v2, "tuneScale", 1); set (v2, "tuneKey", 0);
            auto b = run (e2, v2, voiceLike (285.0, 0.3f), (int) sr);
            const double hz2 = syntri::detectPitch (b.getReadPointer (0) + 30000, 4096, sr).hz;
            const float det = e.tune.detectedHz.load();
            check (std::abs (hz1 - 440.0) < 3.0 && std::abs (hz2 - 293.66) < 3.0 && std::abs (det - 452) < 3,
                   "VocalStudio: afinacion 452 Hz -> " + String (hz1, 1) + " Hz (cromatica), 285 Hz -> " + String (hz2, 1) + " Hz (Do mayor), detectado " + String (det, 1));
        }
        // 2) latencia fija informada y camino limpio sin cambios (todo apagado)
        {
            vs::Engine e; e.prepare (sr, blk);
            auto v = defaults(); allOff (v);
            Random rnd (5);
            std::vector<float> src ((size_t) sr / 2);
            for (auto& x : src) x = rnd.nextFloat() * 0.5f - 0.25f;
            auto a = run (e, v, [&] (int i) { return src[(size_t) i]; }, (int) src.size());
            const int L = e.latencySamples();
            float err = 0; for (int i = L; i < (int) src.size(); ++i) err = jmax (err, std::abs (a.getSample (0, i) - src[(size_t) (i - L)]));
            check (L == (int) std::round (0.02 * sr) && err < 1.0e-4f, "VocalStudio: latencia " + String (L) + " muestras (20 ms) y cadena apagada transparente (error " + String (err, 6) + ")");
        }
        // 3) dinamica: FET y opto reducen, puerta atenua el ruido, de-esser baja las eses
        {
            vs::Engine e; e.prepare (sr, blk);
            auto v = defaults(); allOff (v); set (v, "fetOn", 1); set (v, "fetInput", 24); set (v, "optoOn", 1); set (v, "optoPeak", 70);
            run (e, v, voiceLike (220, 0.6f), (int) sr);
            const float fetGr = e.gr[vs::mFet].load(), optoGr = e.gr[vs::mOpto].load();
            vs::Engine g; g.prepare (sr, blk);
            auto vg = defaults(); allOff (vg); set (vg, "gateOn", 1); set (vg, "gateThresh", -50); set (vg, "gateRange", 40);
            Random rnd (9);
            auto noise = run (g, vg, [&] (int) { return (rnd.nextFloat() * 2 - 1) * 0.0005f; }, (int) sr);
            const float noiseDb = Decibels::gainToDecibels (noise.getRMSLevel (0, 24000, 24000) + 1e-12f, -300.0f);
            vs::Engine d; d.prepare (sr, blk);
            auto vd = defaults(); allOff (vd); set (vd, "desOn", 1); set (vd, "desThresh", -40); set (vd, "desRange", 15); set (vd, "desFreq", 7000);
            auto ess = run (d, vd, [sr] (int i) { return (float) (0.3 * std::sin (2 * MathConstants<double>::pi * 7000.0 * i / sr)); }, (int) sr);
            const float essDb = Decibels::gainToDecibels (ess.getRMSLevel (0, 24000, 24000));
            check (fetGr > 3 && optoGr > 3 && noiseDb < -100 && essDb < -14.0f,
                   "VocalStudio: FET GR " + String (fetGr, 1) + " dB, opto GR " + String (optoGr, 1) + " dB, puerta deja el ruido en " + String (noiseDb, 0) + " dB, de-esser 7 kHz -> " + String (essDb, 1) + " dB");
        }
        // 4) presets (25 por estilo + basicos) estables; reverb y delay dejan cola
        {
            String bad; int styles = 0;
            for (auto& p : vs::factoryPresets())
            {
                if (p.category != "Basicos") ++styles;
                vs::Engine e; e.prepare (sr, blk);
                std::vector<float> v; for (auto& s : vs::paramSpecs()) v.push_back (p.values.at (s.id));
                auto a = run (e, v, voiceLike (196.0, 0.3f), (int) (sr * 0.6));
                bool ok = true; for (int i = 0; i < a.getNumSamples(); ++i) ok = ok && std::isfinite (a.getSample (0, i)) && std::abs (a.getSample (0, i)) < 4.0f;
                if (! ok || a.getRMSLevel (0, 0, a.getNumSamples()) < 1e-4f) bad << p.name << " ";
            }
            vs::Engine e; e.prepare (sr, blk);
            auto v = defaults(); allOff (v); set (v, "revOn", 1); set (v, "revMix", 50); set (v, "dlyOn", 1); set (v, "dlyMix", 50); set (v, "dlyDuck", 0);
            auto a = run (e, v, [&] (int i) { return i < 4800 ? voiceLike (300, 0.3f) (i) : 0.0f; }, (int) sr);
            const float tail = a.getRMSLevel (0, 24000, 12000);
            check (bad.isEmpty() && styles >= 25 && tail > 1e-4f, "VocalStudio: " + String (styles) + " presets por estilo estables; reverb/eco con cola " + String (tail, 5) + " " + bad);
        }
        // 5) referencia: una brillante pide mas agudos que una oscura; curva y ajustes
        {
            AudioBuffer<float> bright (1, (int) sr * 3), dark (1, (int) sr * 3);
            Random rnd (1); float lp = 0;
            for (int i = 0; i < bright.getNumSamples(); ++i)
            {
                const float w = rnd.nextFloat() * 2 - 1; lp += 0.05f * (w - lp);
                const float env = 0.5f + 0.5f * (float) std::sin (i / sr * 6.0);
                bright.setSample (0, i, w * 0.2f * env); dark.setSample (0, i, lp * 0.6f * env);
            }
            auto pb = vs::analyseBuffer (bright, sr), pd = vs::analyseBuffer (dark, sr);
            auto cb = vs::matchCurve (pb, &pd);
            const auto st = vs::matchSettings (pb, nullptr);
            check (pb.valid && pd.valid && pb.brightness > pd.brightness + 10 && cb[22] > cb[3] + 6 && st.count ("optoPeak") && st.count ("airGain"),
                   "VocalStudio: Reference Match (brillo " + String (pb.brightness, 1) + " vs " + String (pd.brightness, 1) + " dB, curva 8k " + String (cb[22], 1) + " dB)");
        }
        // 6) orden de la cadena y ranura VST3 externa (el plugin de prueba: ganancia -6 dB)
        {
            vs::Engine e; e.prepare (sr, blk);
            e.moveModule (vs::mTune, -2);
            const auto o = e.getOrder();
            std::array<int, vs::numChain> bad {}; bad.fill (0);
            e.setOrder (bad);   // no es permutacion: se rechaza
            const bool orderOk = o[0] == vs::mTune && e.getOrder() == o;
            vs::SlotHost sh;
            sh.prepare (sr, blk);
            e.slots = &sh;
            OwnedArray<PluginDescription> found;
            VST3PluginFormat fmt; fmt.findAllTypesForFile (found, pluginFile.getFullPathName());
            String err;
            const bool loaded = ! found.isEmpty() && sh.load (0, *found[0], err);
            auto v = defaults(); allOff (v); set (v, "slotAOn", 1);
            auto a = run (e, v, [] (int i) { return i < 1000 ? 0.0f : 0.5f; }, 20000);
            const float lvl = a.getSample (0, 19000);
            check (orderOk && loaded && std::abs (lvl - 0.25f) < 0.01f, "VocalStudio: cadena reordenable y VST3 externo en INSERT A (" + sh.slotName (0) + ", salida " + String (lvl, 3) + ")");
            e.slots = nullptr;
        }
        // 7) panel (captura si XSTUDIO_VS_SNAPSHOT apunta a un .png)
        {
            PluginDescription d; for (auto& x : fx::nativeInsertDescriptions()) if (x.fileOrIdentifier == "native:vocalstudio") d = x;
            auto ins = fx::createNativeInsert (d);
            ins->prepareToPlay (sr, 512);
            auto* hv = dynamic_cast<vs::Host*> (ins.get());
            if (hv != nullptr) hv->applyPreset (vs::factoryPresets()[0]);
            if (auto* ed = ins->createEditorIfNeeded())
            {
                ed->setSize (vs::Panel::baseW, vs::Panel::baseH);
                auto img = ed->createComponentSnapshot (ed->getLocalBounds());
                const auto out = SystemStats::getEnvironmentVariable ("XSTUDIO_VS_SNAPSHOT", {});
                if (out.isNotEmpty()) { File (out).deleteFile(); FileOutputStream os { File (out) }; PNGImageFormat png; png.writeImageToStream (img, os); }
                check (img.getWidth() > 0 && ins->getLatencySamples() == (int) std::round (0.02 * sr), "VocalStudio: efecto nativo con su frontal de rack y latencia informada al host");
                ins->editorBeingDeleted (ed); delete ed;
            }
        }
    }

    // ---- rendimiento de la consola RETRACKER (lo que usa XTRAKER al reproducir): debe ir muy por debajo del tiempo real
    {
        rtc::Console con;
        const int nch = 8, blk = 512; const double sr = 48000;
        con.prepare (sr, blk);
        con.setNumChannels (nch);
        for (int c = 0; c < nch; ++c) con.setChannel (c, rtc::ChannelSettings::defaultsFor (c == 0 ? "vocals" : c == 1 ? "drums" : c == 2 ? "bass" : "other"));
        AudioBuffer<float> in (2 * nch, blk), out (2, blk);
        Random rnd (3);
        for (int c = 0; c < 2 * nch; ++c) for (int i = 0; i < blk; ++i) in.setSample (c, i, rnd.nextFloat() * 0.2f - 0.1f);
        std::vector<const float*> L, R; std::vector<char> mono (nch, 0);
        for (int c = 0; c < nch; ++c) { L.push_back (in.getReadPointer (2 * c)); R.push_back (in.getReadPointer (2 * c + 1)); }
        const int blocks = (int) (10 * sr / blk);
        const double t0 = Time::getMillisecondCounterHiRes();
        for (int b = 0; b < blocks; ++b) con.process (L.data(), R.data(), (const bool*) mono.data(), blk, out.getWritePointer (0), out.getWritePointer (1));
        const double ms = Time::getMillisecondCounterHiRes() - t0;
        const double load = ms / 10000.0 * 100.0;
        check (load < 35.0, "Consola RETRACKER: 8 canales = " + String (load, 1) + " % de un nucleo en tiempo real");
    }

    // ---- XTRAKER: carga de stems en segundo plano (con cache) e inserts VST / nativos por stem
    {
        const auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("xtk_insert_test");
        dir.deleteRecursively(); dir.createDirectory();
        AudioBuffer<float> tone (2, 48000);
        for (int i = 0; i < 48000; ++i) { const float v = 0.4f * (float) std::sin (2 * MathConstants<double>::pi * 220.0 * i / 48000.0); tone.setSample (0, i, v); tone.setSample (1, i, v); }
        xtk::writeWav32 (dir.getChildFile ("a.wav"), tone, 48000.0);
        xtk::Session ses; ses.dir = dir;
        xtk::Stem st; st.id = "vocals"; st.name = "Voz"; st.original = st.current = dir.getChildFile ("a.wav"); ses.stems.push_back (st);
        xtk::StemPlayer pl;
        std::atomic<bool> loaded { false };
        pl.loadAsync (ses, 48000.0, [&loaded] { loaded = true; });
        const auto t0 = Time::getMillisecondCounter();
        while (pl.isLoading() && Time::getMillisecondCounter() - t0 < 10000) Thread::sleep (5);
        struct Half : TrackInsertProcessor
        {
            void prepare (double, int) override {}
            void process (AudioBuffer<float>& b, int n) override { for (int c = 0; c < b.getNumChannels(); ++c) b.applyGain (c, 0, n, 0.5f); }
            bool isEmpty() const override { return false; }
        } half;
        AudioBuffer<float> out (2, 512);
        auto peakOf = [&] {
            pl.setPositionSeconds (0.2); pl.play();
            out.clear(); pl.addTo (out, 512, 48000.0); pl.stop();
            return out.getMagnitude (0, 0, 512);
        };
        const float before = peakOf();
        pl.setInsert (0, &half);
        const float after = peakOf();
        pl.clearInserts();
        check (pl.numChannels() >= 1 && before > 0.3f && std::abs (after / before - 0.5f) < 0.02f,
               "XTRAKER: stems cargados en segundo plano y rack de inserts por stem (" + String (before, 3) + " -> " + String (after, 3) + ")");
        dir.deleteRecursively();
    }
    std::cout << std::endl << (failures == 0 ? "TODAS LAS PRUEBAS DEL HOST PASARON" : String (failures) + " PRUEBAS FALLARON") << std::endl;
    return failures == 0 ? 0 : 1;
}
