// Pruebas numericas de la suite DSP de SyntriClone Pro.
#include <JuceHeader.h>
#include "dsp/Processors.h"
#include "dsp/NoiseReduction.h"
#include "dsp/BasicOps.h"
#include "dsp/ClassicDsp.h"
#include "dsp/StemSeparator.h"
#include "core/ControlSurface.h"
#include "core/Processing.h"
#include "core/Session.h"
#include "core/LivePreview.h"

using namespace juce;
using namespace syntri;

namespace
{
    int failures = 0;
    void check (bool ok, const String& what)
    {
        std::cout << (ok ? "[ OK ] " : "[FAIL] ") << what << std::endl;
        if (! ok)
            ++failures;
    }

    AudioBuffer<float> sine (double sr, double f, double secs, float amp, int chans = 1)
    {
        AudioBuffer<float> b (chans, (int) (sr * secs));
        for (int ch = 0; ch < chans; ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (ch, i, amp * (float) std::sin (MathConstants<double>::twoPi * f * i / sr));
        return b;
    }

    float rms (const AudioBuffer<float>& b, int ch = 0, int start = 0, int len = -1)
    {
        if (len < 0) len = b.getNumSamples() - start;
        return b.getRMSLevel (ch, start, len);
    }

    /** Frecuencia dominante por cruces por cero. */
    double zeroCrossFreq (const AudioBuffer<float>& b, double sr, int start, int len)
    {
        int crossings = 0;
        const float* d = b.getReadPointer (0);
        for (int i = start + 1; i < start + len; ++i)
            if ((d[i - 1] < 0.0f) != (d[i] < 0.0f))
                ++crossings;
        return crossings * 0.5 * sr / len;
    }

    float dbg (float g) { return Decibels::gainToDecibels (g, -200.0f); }
}


#include "fx/rtconsole/RtConsole.h"
// Render de escenas de la consola RETRACKER (para comparar con el motor original del navegador)
static int rtcRenderScene (const File& scene, const File& outWav)
{
    using namespace syntri::rtc;
    const auto j = JSON::parse (scene);
    const double sr = (double) j["sr"], bpm = (double) j["bpm"], secs = (double) j["seconds"];
    const int len = (int) (sr * secs), blk = 128;
    AudioFormatManager fm; fm.registerBasicFormats();
    auto* chs = j["channels"].getArray();
    std::vector<AudioBuffer<float>> ins; std::vector<char> mono;
    Console con;
    con.setBpm (bpm);
    con.prepare (sr, blk);
    con.setNumChannels (chs->size());
    for (int i = 0; i < chs->size(); ++i)
    {
        const auto c = (*chs)[i];
        std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (scene.getSiblingFile (c["file"].toString())));
        AudioBuffer<float> b ((int) r->numChannels, len); b.clear();
        r->read (&b, 0, (int) jmin ((int64) len, r->lengthInSamples), 0, true, true);
        mono.push_back ((char) (r->numChannels == 1 ? 1 : 0));
        ins.push_back (std::move (b));
        con.setChannel (i, ChannelSettings::fromVar (c["settings"], c["role"].toString()));
    }
    con.setMaster (MasterSettings::fromVar (j["master"]));
    // espera a que las respuestas de las reverbs esten cargadas (la convolucion de JUCE las carga en segundo plano)
    Thread::sleep (600);
    con.snapNextBlock();
    for (int i = 0; i < chs->size(); ++i) if ((bool) (*chs)[i]["throw"]) { Smooth::snap = true; con.dubThrow (i, true); Smooth::snap = false; }
    AudioBuffer<float> out (2, len); out.clear();
    std::vector<const float*> L ((size_t) chs->size()), R ((size_t) chs->size());
    std::vector<bool> mv; for (auto m : mono) mv.push_back (m != 0);
    std::unique_ptr<bool[]> mb (new bool[(size_t) chs->size() + 1]);
    for (size_t i = 0; i < mono.size(); ++i) mb[i] = mono[i] != 0;
    for (int p = 0; p < len; p += blk)
    {
        const int n = jmin (blk, len - p);
        for (size_t i = 0; i < ins.size(); ++i)
        {
            L[i] = ins[i].getReadPointer (0) + p;
            R[i] = ins[i].getReadPointer (jmin (1, ins[i].getNumChannels() - 1)) + p;
        }
        con.process (L.data(), R.data(), mb.get(), n, out.getWritePointer (0) + p, out.getWritePointer (1) + p);
    }
    outWav.deleteFile();
    WavAudioFormat wav;
    std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (new FileOutputStream (outWav), sr, 2, 32, {}, 0));
    w->writeFromAudioSampleBuffer (out, 0, len);
    return 0;
}

int main()
{
    if (auto sc = SystemStats::getEnvironmentVariable ("XSTUDIO_RTC_SCENE", {}); sc.isNotEmpty())
        return rtcRenderScene (File (sc), File (SystemStats::getEnvironmentVariable ("XSTUDIO_RTC_OUT", "/tmp/rtc_out.wav")));

    const double sr = 44100.0;
    auto noProgress = [] (double) { return true; };

    // ---- Hard limiting
    {
        auto b = sine (sr, 220.0, 2.0, 1.0f, 2);
        syntri::dsp::hardLimit (b, sr, -6.0f, 6.0f, 5.0f, 100.0f, true);
        const float pk = b.getMagnitude (0, b.getNumSamples());
        check (pk <= Decibels::decibelsToGain (-6.0f) + 1.0e-5f, "Hard limit: pico <= -6 dB (" + String (dbg (pk), 2) + " dB)");
        check (rms (b) > 0.3f, "Hard limit: conserva energia (rms " + String (rms (b), 3) + ")");
    }

    // ---- Ecualizador parametrico: +12 dB a 1 kHz
    {
        auto b = sine (sr, 1000.0, 1.0, 0.1f);
        syntri::dsp::applyEq (b, sr, { { 0, 1000.0f, 12.0f, 1.0f, true } }, 0.0f);
        const float gain = dbg (rms (b, 0, 22050, 11025) / (0.1f / std::sqrt (2.0f)));
        check (std::abs (gain - 12.0f) < 0.5f, "EQ pico 1 kHz +12 dB -> " + String (gain, 2) + " dB");
        auto c = sine (sr, 100.0, 1.0, 0.1f);
        syntri::dsp::applyEq (c, sr, { { 0, 1000.0f, 12.0f, 4.0f, true } }, 0.0f);
        const float off = dbg (rms (c, 0, 22050, 11025) / (0.1f / std::sqrt (2.0f)));
        check (std::abs (off) < 0.5f, "EQ pico no afecta 100 Hz -> " + String (off, 2) + " dB");
    }

    // ---- Ecualizador grafico: Q de 10 bandas
    check (std::abs (syntri::dsp::graphicEqQ (10) - 1.414f) < 0.01f, "EQ grafico: Q de octava = 1.414");
    check (syntri::dsp::graphicEqFrequencies (30).size() == 30 && syntri::dsp::graphicEqFrequencies (20).size() == 20, "EQ grafico: 10/20/30 bandas");

    // ---- Compresor 4:1 umbral -20 dB, entrada a -6 dB => salida ~ -16.5 dB
    {
        auto b = sine (sr, 500.0, 2.0, Decibels::decibelsToGain (-6.0f));
        syntri::dsp::DynamicsSettings s;
        s.curve.gateThresh = -100; s.curve.expThresh = -100; s.curve.expRatio = 1;
        s.curve.compThresh = -20; s.curve.compRatio = 4; s.curve.knee = 0; s.curve.limitThresh = 0;
        s.attackMs = 1; s.releaseMs = 50;
        syntri::dsp::processDynamics (b, sr, s, noProgress);
        const float outPk = b.getMagnitude (0, 44100, 22050);
        check (std::abs (dbg (outPk) - (-16.5f)) < 1.0f, "Compresor 4:1: -6 dB -> " + String (dbg (outPk), 2) + " dB (esperado -16.5)");
        syntri::dsp::DynamicsCurve c = s.curve;
        check (std::abs (c.outputFor (-40.0f) + 40.0f) < 0.01f, "Curva: bajo el umbral es lineal");
    }

    // ---- Puerta de ruido
    {
        auto b = sine (sr, 500.0, 1.0, Decibels::decibelsToGain (-60.0f));
        syntri::dsp::DynamicsSettings s;
        s.curve.gateThresh = -40; s.curve.expThresh = -40; s.curve.compThresh = 0; s.curve.compRatio = 1;
        syntri::dsp::processDynamics (b, sr, s, noProgress);
        check (dbg (b.getMagnitude (0, 22050, 22050)) < -100.0f, "Puerta: senal de -60 dB silenciada");
    }

    // ---- Reduccion de ruido
    {
        Random r (42);
        auto noise = AudioBuffer<float> (1, (int) sr * 2);
        for (int i = 0; i < noise.getNumSamples(); ++i)
            noise.setSample (0, i, (r.nextFloat() * 2.0f - 1.0f) * 0.05f);
        auto profile = computeNoiseProfile (noise, sr, 12);

        auto signal = sine (sr, 440.0, 3.0, 0.5f);
        AudioBuffer<float> mixed (signal);
        for (int i = 0; i < mixed.getNumSamples(); ++i)
            mixed.getWritePointer (0)[i] += (r.nextFloat() * 2.0f - 1.0f) * 0.05f;

        NoiseReductionSettings s;
        s.fftOrder = 12; s.reductionDb = 40; s.sensitivity = 2.0f;
        applyNoiseReduction (mixed, sr, profile, s, noProgress);

        AudioBuffer<float> residual (mixed);
        residual.addFrom (0, 0, signal, 0, 0, signal.getNumSamples(), -1.0f);
        const float noiseBefore = 0.05f / std::sqrt (3.0f);
        const float noiseAfter = rms (residual, 0, 22050, 88200);
        check (dbg (noiseAfter / noiseBefore) < -10.0f, "Noise Reduction: ruido reducido " + String (dbg (noiseAfter / noiseBefore), 1) + " dB");
        const float toneDb = dbg (rms (mixed, 0, 22050, 88200) / rms (signal, 0, 22050, 88200));
        check (std::abs (toneDb) < 1.0f, "Noise Reduction: el tono se conserva (" + String (toneDb, 2) + " dB)");

        auto ident = sine (sr, 440.0, 1.0, 0.5f);
        AudioBuffer<float> identIn (ident);
        NoiseReductionSettings zero = s;
        zero.reductionDb = 0.0f;
        applyNoiseReduction (ident, sr, profile, zero, noProgress);
        identIn.addFrom (0, 0, ident, 0, 0, ident.getNumSamples(), -1.0f);
        check (dbg (rms (identIn, 0, 4410, 30000) / 0.35f) < -60.0f, "Noise Reduction: 0 dB es transparente (error " + String (dbg (rms (identIn, 0, 4410, 30000) / 0.35f), 1) + " dB)");

        AudioBuffer<float> pure (1, (int) sr);
        for (int i = 0; i < pure.getNumSamples(); ++i)
            pure.setSample (0, i, (r.nextFloat() * 2.0f - 1.0f) * 0.05f);
        applyNoiseReduction (pure, sr, profile, s, noProgress);
        check (dbg (rms (pure, 0, 4410, 30000) / noiseBefore) < -20.0f, "Noise Reduction: ruido puro atenuado " + String (dbg (rms (pure, 0, 4410, 30000) / noiseBefore), 1) + " dB");
    }

    // ---- Time stretch (x2) conserva el tono
    {
        auto b = sine (sr, 440.0, 2.0, 0.5f);
        auto s = syntri::dsp::timeStretch (b, 2.0, 11, noProgress);
        check (std::abs (s.getNumSamples() - b.getNumSamples() * 2) <= 2, "Time stretch x2: duracion doble");
        const double f = zeroCrossFreq (s, sr, 44100, 88200);
        check (std::abs (f - 440.0) < 5.0, "Time stretch x2: tono 440 Hz -> " + String (f, 1) + " Hz");
        check (std::abs (dbg (rms (s, 0, 44100, 88200) / rms (b))) < 1.5f, "Time stretch: nivel conservado (" + String (dbg (rms (s, 0, 44100, 88200) / rms (b)), 2) + " dB)");
    }

    // ---- Pitch shift +12 semitonos duplica la frecuencia
    {
        auto b = sine (sr, 300.0, 2.0, 0.5f);
        auto s = syntri::dsp::pitchShift (b, 12.0, 11, noProgress);
        check (s.getNumSamples() == b.getNumSamples(), "Pitch shift: duracion conservada");
        const double f = zeroCrossFreq (s, sr, 22050, 44100);
        check (std::abs (f - 600.0) < 8.0, "Pitch shift +12: 300 Hz -> " + String (f, 1) + " Hz");
    }

    // ---- Remuestreo
    {
        auto b = sine (sr, 1000.0, 1.0, 0.5f);
        auto r = resampleBuffer (b, 44100.0, 48000.0);
        check (std::abs (r.getNumSamples() - 48000) <= 1, "Remuestreo 44.1k -> 48k: longitud");
        const double f = zeroCrossFreq (r, 48000.0, 4800, 38400);
        check (std::abs (f - 1000.0) < 3.0, "Remuestreo: frecuencia conservada (" + String (f, 1) + " Hz)");
    }

    // ---- Normalizar / invertir / reversa / fundidos
    {
        auto b = sine (sr, 100.0, 0.5, 0.25f);
        ops::normalize (b, -1.0f, false, true);
        check (std::abs (dbg (b.getMagnitude (0, b.getNumSamples())) + 1.0f) < 0.01f, "Normalizar a -1 dB");
        auto c = sine (sr, 100.0, 0.1, 0.5f);
        const float first = c.getSample (0, 10);
        ops::invert (c);
        check (std::abs (c.getSample (0, 10) + first) < 1.0e-7f, "Invertir");
        const float last = c.getSample (0, c.getNumSamples() - 1);
        ops::reverse (c);
        check (c.getSample (0, 0) == last, "Reversa");
        auto d = sine (sr, 100.0, 0.1, 0.5f);
        ops::fade (d, true, 0);
        check (d.getSample (0, 0) == 0.0f, "Fundido de entrada empieza en silencio");
    }

    // ---- Eco y reverb generan cola
    {
        AudioBuffer<float> b (2, (int) sr);
        b.clear();
        b.setSample (0, 0, 1.0f);
        b.setSample (1, 0, 1.0f);
        syntri::dsp::echo (b, sr, 100.0f, 100.0f, 50.0f, 100.0f, 20000.0f, false, 100.0f);
        check (std::abs (b.getSample (0, 4410)) > 0.5f, "Eco: primera repeticion a 100 ms");
        AudioBuffer<float> rv (2, (int) sr);
        rv.clear();
        rv.setSample (0, 100, 1.0f);
        syntri::dsp::reverb (rv, sr, 80, 40, 100, 50, 100, 10, 50, 10000);
        check (rv.getRMSLevel (0, 8000, 20000) > 1.0e-5f, "Reverb: genera cola");
    }

    // ---- Sesion multipista: ganancia, paneo, envolventes, buses, solo, proyecto
    {
        Session sess;
        sess.reset (sr, 2);
        AudioBuffer<float> dc (1, (int) sr);
        for (int i = 0; i < dc.getNumSamples(); ++i) dc.setSample (0, i, 0.5f);
        auto audio = sess.makeAudio (std::move (dc), sr, "dc");
        sess.modify ("clip", [audio] (SessionState& st) {
            Clip c; c.id = 1; c.audio = audio; c.start = 1.0; c.length = 1.0;
            st.tracks[0].clips.push_back (c);
        });
        check (std::abs (sess.getLengthSeconds() - 2.0) < 1e-9, "Sesion: duracion = fin del ultimo clip");
        auto mix = sess.renderOffline (0.0, 2.0, nullptr);
        check (mix.getNumSamples() == (int) (2 * sr), "Mixdown: longitud correcta");
        check (std::abs (mix.getSample (0, (int) (1.5 * sr)) - 0.5f) < 1e-4f && std::abs (mix.getSample (1, (int) (1.5 * sr)) - 0.5f) < 1e-4f,
               "Mixdown: clip a 0 dB centrado");
        check (std::abs (mix.getSample (0, (int) (0.5 * sr))) < 1e-6f, "Mixdown: silencio antes del clip");

        sess.modify ("pan", [] (SessionState& st) { st.tracks[0].pan = -1.0f; st.tracks[0].volumeDb = -6.0f; });
        mix = sess.renderOffline (1.4, 1.6, nullptr);
        check (std::abs (mix.getSample (1, 100)) < 1e-6f, "Paneo a la izquierda: canal derecho en silencio");
        check (std::abs (dbg (mix.getSample (0, 100) / 0.5f) + 6.0f) < 0.05f, "Volumen de pista -6 dB");

        sess.modify ("env", [] (SessionState& st) {
            auto& c = st.tracks[0].clips[0];
            st.tracks[0].pan = 0.0f; st.tracks[0].volumeDb = 0.0f;
            c.volume.points = { { 0.0, 0.0f }, { 1.0, 1.0f } };
        });
        mix = sess.renderOffline (1.0, 2.0, nullptr);
        check (std::abs (mix.getSample (0, (int) (0.5 * sr)) - 0.25f) < 0.002f, "Envolvente de volumen: rampa lineal al 50 %");

        sess.addBus();
        sess.modify ("bus", [] (SessionState& st) { st.tracks[0].output = 1; st.buses[0].volumeDb = -6.0f; st.tracks[0].clips[0].volume.points.clear(); });
        mix = sess.renderOffline (1.4, 1.6, nullptr);
        check (std::abs (dbg (mix.getSample (0, 100) / 0.5f) + 6.0f) < 0.05f, "Ruteo a bus auxiliar con -6 dB");

        sess.modify ("solo", [] (SessionState& st) { st.tracks[1].solo = true; });
        mix = sess.renderOffline (1.4, 1.6, nullptr);
        check (mix.getMagnitude (0, mix.getNumSamples()) < 1e-6f, "Solo en otra pista silencia esta");
        sess.getUndoManager().undo();
        mix = sess.renderOffline (1.4, 1.6, nullptr);
        check (mix.getMagnitude (0, mix.getNumSamples()) > 0.1f, "Deshacer en la sesion");

        auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("syntri-test-" + String (Random::getSystemRandom().nextInt()));
        dir.createDirectory();
        auto proj = dir.getChildFile ("prueba.sclp");
        String err;
        sess.modify ("env2", [] (SessionState& st) { st.tracks[0].clips[0].pan.points = { { 0.0, -0.5f }, { 1.0, 0.5f } }; });
        check (sess.saveProject (proj, err), "Guardar proyecto " + err);
        AudioFormatManager fm;
        fm.registerBasicFormats();
        Session loaded;
        check (loaded.loadProject (proj, fm, err) && err.isEmpty(), "Abrir proyecto " + err);
        check (loaded.getState().tracks.size() == 2 && loaded.getState().tracks[0].clips.size() == 1
                   && loaded.getState().tracks[0].clips[0].pan.points.size() == 2 && loaded.getState().buses.size() == 1,
               "Proyecto: pistas, clips, envolventes y buses conservados");
        auto a = sess.renderOffline (0.0, 2.0, nullptr);
        auto b = loaded.renderOffline (0.0, 2.0, nullptr);
        a.addFrom (0, 0, b, 0, 0, a.getNumSamples(), -1.0f);
        check (a.getMagnitude (0, 0, a.getNumSamples()) < 1e-5f, "Proyecto: la mezcla es identica tras recargar");
        dir.deleteRecursively();
    }

    // ---- Vista previa en vivo: render inicial, cambio en caliente, bypass y bucle
    {
        LivePreview lp;
        AudioBuffer<float> src (2, 1000);
        for (int i = 0; i < 1000; ++i) for (int ch = 0; ch < 2; ++ch) src.setSample (ch, i, 1.0f);
        auto gainRender = [] (float g) {
            return [g] (AudioBuffer<float>& b, double, const std::function<bool()>&) { b.applyGain (g); };
        };
        lp.start (std::move (src), 44100.0, 500, gainRender (0.5f));
        AudioBuffer<float> out (2, 100);
        lp.renderBlock (out, 100, 0);
        check (std::abs (out.getSample (0, 10) - 0.5f) < 1e-6f, "Vista previa: render inicial procesado");
        lp.update (gainRender (0.25f));
        // el nuevo render se hace en segundo plano: se espera (hasta 10 s, para maquinas lentas) a que llegue
        for (int i = 0; i < 1000; ++i)
        {
            lp.renderBlock (out, 100, 0);
            if (! lp.isRendering() && std::abs (out.getSample (1, 10) - 0.25f) < 1e-6f) break;
            Thread::sleep (10);
        }
        check (std::abs (out.getSample (1, 10) - 0.25f) < 1e-6f, "Vista previa: cambio de parametros aplicado en caliente");
        lp.setBypass (true);
        lp.renderBlock (out, 100, 0);
        check (std::abs (out.getSample (0, 10) - 1.0f) < 1e-6f, "Vista previa: bypass reproduce el original");
        lp.setBypass (false);
        lp.renderBlock (out, 100, 1950);
        check (std::abs (out.getSample (0, 60) - 0.25f) < 1e-6f, "Vista previa: bucle continuo al pasar el final");
        check (lp.mapToDoc (1100) == 600, "Vista previa: el cabezal se mapea a la posicion del documento");
    }

    // ================= Efectos clasicos de Cool Edit (Hito 11)
    {
        namespace cl = syntri::dsp::classic;
        // Convolucion FFT == convolucion directa
        std::vector<float> x (30000), h (3000);
        Random r (3);
        for (auto& v : x) v = r.nextFloat() - 0.5f;
        for (auto& v : h) v = (r.nextFloat() - 0.5f) * 0.1f;
        auto y = cl::fftConvolve (x.data(), (int) x.size(), h.data(), (int) h.size());
        double maxErr = 0;
        for (int i : { 0, 17, 2999, 15000, 32998 })
        {
            double d = 0;
            for (int k = 0; k < (int) h.size(); ++k)
                if (i - k >= 0 && i - k < (int) x.size()) d += (double) x[(size_t) (i - k)] * h[(size_t) k];
            maxErr = jmax (maxErr, std::abs (d - y[(size_t) i]));
        }
        check (maxErr < 1e-4, "Convolucion FFT coincide con la directa (err " + String (maxErr, 7) + ")");

        // Filtros cientificos: -3 dB (Butterworth/Bessel) en el corte, rechazo en banda eliminada
        for (int fam = 0; fam < 3; ++fam)
        {
            auto secs = cl::designScientific ((cl::Family) fam, cl::Response::lowPass, 6, sr, 1000.0, 0.0, 1.0);
            auto mag = [&] (double f) { double m = 1; for (auto& q : secs) m *= q.magnitude (sr, f); return dbg ((float) m); };
            const String nm = fam == 0 ? "Butterworth" : fam == 1 ? "Chebyshev" : "Bessel";
            check (std::abs (mag (50)) < (fam == 1 ? 1.05f : 0.1f), nm + " LP orden 6: banda de paso plana (" + String (mag (50), 2) + " dB)");
            if (fam != 1) check (std::abs (mag (1000) + 3.01f) < 0.3f, nm + " LP: -3 dB en el corte (" + String (mag (1000), 2) + " dB)");
            check (mag (8000) < (fam == 2 ? -40.0f : -60.0f), nm + " LP: rechazo a 8 kHz (" + String (mag (8000), 1) + " dB)");
        }
        {
            auto secs = cl::designScientific (cl::Family::butterworth, cl::Response::highPass, 4, sr, 500.0, 0, 0);
            auto mag = [&] (double f) { double m = 1; for (auto& q : secs) m *= q.magnitude (sr, f); return dbg ((float) m); };
            check (std::abs (mag (500) + 3.01f) < 0.3f && mag (100) < -50.0f && std::abs (mag (10000)) < 0.1f, "Butterworth paso alto 500 Hz");
            auto bp = cl::designScientific (cl::Family::butterworth, cl::Response::bandPass, 4, sr, 800.0, 1250.0, 0);
            auto magb = [&] (double f) { double m = 1; for (auto& q : bp) m *= q.magnitude (sr, f); return dbg ((float) m); };
            check (std::abs (magb (1000)) < 0.2f && magb (100) < -60.0f && magb (10000) < -60.0f, "Butterworth paso banda 800-1250 Hz");
            auto bs = cl::designScientific (cl::Family::chebyshev, cl::Response::bandStop, 3, sr, 900.0, 1100.0, 0.5);
            auto mags = [&] (double f) { double m = 1; for (auto& q : bs) m *= q.magnitude (sr, f); return dbg ((float) m); };
            check (mags (995) < -30.0f && std::abs (mags (100)) < 0.6f, "Chebyshev elimina banda 900-1100 Hz (" + String (mags (995), 1) + " dB)");
        }

        // Filtro FFT: corte de graves (curva -60 dB por debajo de ~300 Hz)
        {
            std::vector<float> curve (24, 0.0f);
            for (int i = 0; i < 6; ++i) curve[(size_t) i] = -60.0f;
            auto lo = sine (sr, 60.0, 1.0, 0.5f), hi = sine (sr, 3000.0, 1.0, 0.5f);
            cl::fftFilter (lo, sr, curve, 13, noProgress);
            cl::fftFilter (hi, sr, curve, 13, noProgress);
            check (dbg (rms (lo, 0, 10000, 20000) / 0.3536f) < -40.0f, "Filtro FFT atenua 60 Hz (" + String (dbg (rms (lo, 0, 10000, 20000) / 0.3536f), 1) + " dB)");
            check (std::abs (dbg (rms (hi, 0, 10000, 20000) / 0.3536f)) < 0.5f, "Filtro FFT conserva 3 kHz");
        }

        // Notch a 1 kHz
        {
            auto b = sine (sr, 1000.0, 1.0, 0.5f);
            cl::notchFilter (b, sr, { { 1000.0f, true } }, 60.0f, 8.0f, true);
            check (dbg (rms (b, 0, 20000, 20000) / 0.3536f) < -40.0f, "Notch elimina 1 kHz");
        }

        // Eliminador de clics: senal con clics -> se detectan y la senal vuelve cerca del original
        {
            auto clean = sine (sr, 440.0, 1.0, 0.3f);
            auto b = clean;
            for (int p : { 5000, 12000, 23000, 31000 }) { b.setSample (0, p, 0.95f); b.setSample (0, p + 1, -0.8f); }
            const int fixedN = cl::clickPopEliminator (b, sr, 60.0f, 2.0f, noProgress);
            float err = 0;
            for (int p : { 5000, 12000, 23000, 31000 }) err = jmax (err, std::abs (b.getSample (0, p) - clean.getSample (0, p)));
            check (fixedN >= 4 && err < 0.05f, "Eliminador de clics: " + String (fixedN) + " reparados, error max " + String (err, 4));
        }

        // Restauracion de recortes
        {
            auto clean = sine (sr, 200.0, 0.5, 1.0f);
            auto b = clean;
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, jlimit (-0.8f, 0.8f, b.getSample (0, i)));
            const int runs = cl::clipRestoration (b, 99.0f, 3, 0.0f);
            const float pk = b.getMagnitude (0, 0, b.getNumSamples());
            check (runs > 50 && pk > 0.9f, "Restauracion de recortes: " + String (runs) + " tramos, pico " + String (pk, 3));
        }

        // Pitch Bender: +12 semitonos constantes = doble de frecuencia y mitad de duracion
        {
            auto b = sine (sr, 300.0, 1.0, 0.5f);
            auto out = cl::pitchBend (b, { 12.0f, 12.0f });
            check (std::abs (out.getNumSamples() - 22050) < 10, "Pitch Bender +12: duracion a la mitad");
            check (std::abs (zeroCrossFreq (out, sr, 2000, 15000) - 600.0) < 3.0, "Pitch Bender +12: 600 Hz");
        }

        // Doppler: la frecuencia baja al pasar la fuente
        {
            auto b = sine (sr, 1000.0, 2.0, 0.5f, 2);
            cl::DopplerSettings s; s.distance = 5; s.speed = 40; s.passPoint = 0.5f; s.adjustPan = false;
            cl::doppler (b, sr, s);
            const double f1 = zeroCrossFreq (b, sr, 4000, 8000), f2 = zeroCrossFreq (b, sr, 76000, 8000);
            check (f1 > 1080 && f2 < 920, "Doppler: " + String (f1, 0) + " Hz acercandose, " + String (f2, 0) + " Hz alejandose");
        }

        // DTMF: el digito 5 contiene 770 y 1336 Hz
        {
            auto d = cl::dtmf (8000.0, 1, { 5 }, 200.0f, 0.0f, -6.0f, 0.0f);
            auto goertzel = [&] (double f) {
                double s1 = 0, s2 = 0; const double c = 2 * std::cos (MathConstants<double>::twoPi * f / 8000.0);
                for (int i = 0; i < d.getNumSamples(); ++i) { const double s0 = d.getSample (0, i) + c * s1 - s2; s2 = s1; s1 = s0; }
                return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2);
            };
            check (goertzel (770) > 20 * goertzel (697) && goertzel (1336) > 20 * goertzel (1209), "DTMF: digito 5 = 770 + 1336 Hz");
            check (d.getNumSamples() == 1600, "DTMF: duracion del tono");
        }

        // Vocoder, reverberacion completa, camara de eco y phaser: estabilidad
        {
            auto b = sine (sr, 220.0, 1.0, 0.5f, 2);
            cl::VocoderSettings vs; cl::vocoder (b, sr, vs, noProgress);
            bool ok = b.getMagnitude (0, b.getNumSamples()) < 4.0f && b.getRMSLevel (0, 0, b.getNumSamples()) > 0.01f;
            auto r = sine (sr, 220.0, 0.3, 0.5f, 2);
            r.setSize (2, (int) (sr * 3), true, true);
            cl::FullReverbSettings fr; cl::fullReverb (r, sr, fr, noProgress);
            const float tail = r.getRMSLevel (0, (int) (sr * 1.0), 4410), late = r.getRMSLevel (0, (int) (sr * 2.8), 4410);
            ok = ok && tail > 1e-3f && late < tail && r.getMagnitude (0, r.getNumSamples()) < 3.0f;
            check (ok, "Vocoder y reverberacion completa estables (cola " + String (dbg (tail), 1) + " dB -> " + String (dbg (late), 1) + " dB)");
            auto e = sine (sr, 300.0, 0.5, 0.5f, 2);
            cl::Room room; cl::echoChamber (e, sr, room, 100.0f, 50.0f, noProgress);
            auto p = sine (sr, 300.0, 0.5, 0.5f, 2);
            cl::sweepingPhaser (p, sr, 8, 0.5f, 200.0f, 4000.0f, 60.0f, 50.0f, 90.0f, true);
            check (e.getMagnitude (0, e.getNumSamples()) < 3.0f && p.getMagnitude (0, p.getNumSamples()) < 3.0f, "Camara de eco y phaser estables");
        }
        // Mezclador de canales: intercambio L/R
        {
            AudioBuffer<float> b (2, 4); b.clear(); b.setSample (0, 0, 1.0f);
            cl::channelMixer (b, 0, 100, 100, 0, false, false);
            check (b.getSample (1, 0) == 1.0f && b.getSample (0, 0) == 0.0f, "Mezclador de canales: intercambiar L/R");
        }
    }

    // ---- Automatizacion de la sesion (Hito 14)
    {
        Session sess;
        sess.reset (sr, 1);
        AudioBuffer<float> dc (1, (int) (2 * sr));
        for (int i = 0; i < dc.getNumSamples(); ++i) dc.setSample (0, i, 0.5f);
        auto audio = sess.makeAudio (std::move (dc), sr, "dc");
        sess.modify ("clip", [audio] (SessionState& st) {
            Clip c; c.id = 1; c.audio = audio; c.start = 0.0; c.length = 2.0;
            st.tracks[0].clips.push_back (c);
        });
        // Escritura: 0 dB hasta 1 s, luego -12 dB
        const float n0 = automation::dbToVolNorm (0.0f), n12 = automation::dbToVolNorm (-12.0f);
        sess.writeAutomation (0, "vol", 0.0, 0.99, n0);
        sess.writeAutomation (0, "vol", 1.0, 2.0, n12);
        sess.writeAutomation (0, "pan", 0.0, 2.0, 0.0f); // todo a la izquierda
        auto mix = sess.renderOffline (0.0, 2.0, nullptr);
        check (std::abs (dbg (mix.getSample (0, (int) (0.5 * sr)) / 0.5f)) < 0.1f, "Automatizacion: 0 dB en la primera mitad");
        check (std::abs (dbg (mix.getSample (0, (int) (1.6 * sr)) / 0.5f) + 12.0f) < 0.2f, "Automatizacion: -12 dB tras el punto escrito ("
               + String (dbg (mix.getSample (0, (int) (1.6 * sr)) / 0.5f), 2) + " dB)");
        check (std::abs (mix.getSample (1, (int) (0.5 * sr))) < 1e-5f, "Automatizacion de paneo: derecha en silencio");
        sess.modify ("modo", [] (SessionState& st) { st.tracks[0].autoMode = AutoMode::off; });
        mix = sess.renderOffline (0.0, 2.0, nullptr);
        check (std::abs (dbg (mix.getSample (0, (int) (1.6 * sr)) / 0.5f)) < 0.1f && std::abs (mix.getSample (1, (int) (0.5 * sr)) - 0.5f) < 1e-4f,
               "Modo Off: se ignora la automatizacion");
        sess.modify ("modo", [] (SessionState& st) { st.tracks[0].autoMode = AutoMode::touch; });
        sess.setTouched (0, Session::touchVol | Session::touchPan);
        mix = sess.renderOffline (0.0, 2.0, nullptr);
        check (std::abs (dbg (mix.getSample (0, (int) (1.6 * sr)) / 0.5f)) < 0.1f, "Touch: mientras se toca el fader manda el usuario");
        sess.setTouched (0, 0);
        // Mute automatizado
        sess.writeAutomation (0, "mute", 0.0, 1.0, 0.0f);
        sess.writeAutomation (0, "mute", 1.0, 2.0, 1.0f);
        mix = sess.renderOffline (0.0, 2.0, nullptr);
        check (std::abs (mix.getSample (0, (int) (1.6 * sr))) < 1e-6f && std::abs (mix.getSample (0, (int) (0.5 * sr))) > 0.1f, "Automatizacion de mute");
        // Guardar y abrir
        auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("syntri-auto-test-" + String::toHexString (Random::getSystemRandom().nextInt64()) + ".sclp");
        String err;
        check (sess.saveProject (f, err), "Automatizacion: guardar proyecto " + err);
        Session b;
        AudioFormatManager fm; fm.registerBasicFormats();
        check (b.loadProject (f, fm, err), "Automatizacion: abrir proyecto " + err);
        const auto* lv = automation::find (b.getState().tracks[0].automation, AutomationLane::vol);
        check (lv != nullptr && b.getState().tracks[0].autoMode == AutoMode::touch && std::abs (lv->valueAt (1.5) - n12) < 1e-4f,
               "Automatizacion: carriles y modo conservados en el proyecto");
        f.deleteFile();
        f.getSiblingFile ("syntri-auto-test_audio").deleteRecursively();
    }

    // ---- Separacion de stems (Hito 16)
    {
        const int len = (int) (4.0 * sr);
        AudioBuffer<float> mixb (2, len);
        mixb.clear();
        Random r (11);
        for (int i = 0; i < len; ++i)
        {
            const double t = i / sr;
            const float bass = 0.3f * (float) std::sin (MathConstants<double>::twoPi * 55.0 * t);
            const float voc = 0.15f * (float) (std::sin (MathConstants<double>::twoPi * 440.0 * t) + 0.5 * std::sin (MathConstants<double>::twoPi * 880.0 * t));
            const float other = 0.2f * (float) std::sin (MathConstants<double>::twoPi * 1250.0 * t);
            const int ph = i % (int) (0.5 * sr);
            const float drum = ph < (int) (0.06 * sr) ? (r.nextFloat() * 2 - 1) * 0.6f * std::exp (-ph / (0.012f * (float) sr)) : 0.0f;
            mixb.setSample (0, i, bass + voc + other + drum);
            mixb.setSample (1, i, bass + voc + drum);
        }
        auto st = syntri::dsp::separateStems (mixb, sr, {}, noProgress);
        // la suma de los stems reconstruye la mezcla
        double err = 0, ref = 0;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 4096; i < len - 4096; ++i)
            {
                const float sum = st.vocals.getSample (ch, i) + st.drums.getSample (ch, i) + st.bass.getSample (ch, i) + st.other.getSample (ch, i);
                err += std::pow (sum - mixb.getSample (ch, i), 2.0);
                ref += std::pow (mixb.getSample (ch, i), 2.0);
            }
        check (10.0 * std::log10 (err / ref + 1e-30) < -60.0, "Stems: la suma reconstruye la mezcla (" + String (10.0 * std::log10 (err / ref + 1e-30), 1) + " dB)");
        auto tone = [&] (const AudioBuffer<float>& b, int ch, double f) {
            double s1 = 0, s2 = 0; const double c = 2 * std::cos (MathConstants<double>::twoPi * f / sr);
            for (int i = (int) sr; i < (int) (3 * sr); ++i) { const double s0 = b.getSample (ch, i) + c * s1 - s2; s2 = s1; s1 = s0; }
            return s1 * s1 + s2 * s2 - c * s1 * s2;
        };
        auto share = [&] (const AudioBuffer<float>& target, int ch, double f) {
            const double tot = tone (st.vocals, ch, f) + tone (st.drums, ch, f) + tone (st.bass, ch, f) + tone (st.other, ch, f);
            return tone (target, ch, f) / jmax (1e-12, tot);
        };
        check (share (st.bass, 1, 55.0) > 0.8, "Stems: el bajo (55 Hz) va al stem de bajo (" + String (share (st.bass, 1, 55.0) * 100, 0) + " %)");
        check (share (st.vocals, 1, 440.0) > 0.6, "Stems: la voz centrada (440 Hz) va al stem de voz (" + String (share (st.vocals, 1, 440.0) * 100, 0) + " %)");
        check (share (st.other, 0, 1250.0) > 0.6, "Stems: el instrumento lateral (1.25 kHz) va a Resto (" + String (share (st.other, 0, 1250.0) * 100, 0) + " %)");
        // la bateria: energia de alta frecuencia justo despues del golpe
        auto hiEnergy = [&] (const AudioBuffer<float>& b) {
            double e = 0;
            for (int k = 1; k < 7; ++k) { const int p0 = (int) (k * 0.5 * sr); for (int i = p0; i < p0 + (int) (0.03 * sr); ++i) { const float d = b.getSample (1, i) - b.getSample (1, i - 1); e += d * d; } }
            return e;
        };
        const double dr = hiEnergy (st.drums), totHi = dr + hiEnergy (st.vocals) + hiEnergy (st.bass) + hiEnergy (st.other);
        check (dr / totHi > 0.6, "Stems: los golpes van al stem de bateria (" + String (dr / totHi * 100, 0) + " %)");
    }

    // ---- Superficie de control Mackie (TASCAM Model 12 en modo MCU)
    {
        Session sess;
        sess.reset (sr, 12);
        ControlSurface cs (sess);
        int plays = 0, stops = 0;
        cs.onPlay = [&] { ++plays; };
        cs.onStop = [&] { ++stops; };
        cs.handleMessage (MidiMessage::pitchWheel (1, ControlSurface::dbToFader (-6.0f)));
        check (std::abs (sess.getState().tracks[0].volumeDb + 6.0f) < 0.3f, "MCU: fader 1 -> pista 1 a -6 dB (" + String (sess.getState().tracks[0].volumeDb, 2) + ")");
        cs.handleMessage (MidiMessage::pitchWheel (9, ControlSurface::dbToFader (0.0f)));
        check (std::abs (sess.getState().masterDb) < 0.3f, "MCU: fader maestro a 0 dB");
        cs.handleMessage (MidiMessage::noteOn (1, 0x10 + 2, (uint8) 127));
        cs.handleMessage (MidiMessage::noteOn (1, 0x08 + 3, (uint8) 127));
        cs.handleMessage (MidiMessage::noteOn (1, 0x00 + 4, (uint8) 127));
        check (sess.getState().tracks[2].mute && sess.getState().tracks[3].solo && sess.getState().tracks[4].armed, "MCU: MUTE / SOLO / REC por pista");
        cs.handleMessage (MidiMessage::noteOn (1, 0x2F, (uint8) 127));   // banco >
        cs.handleMessage (MidiMessage::pitchWheel (1, ControlSurface::dbToFader (-12.0f)));
        check (cs.getBank() == 1 && std::abs (sess.getState().tracks[8].volumeDb + 12.0f) < 0.3f, "MCU: banco 2 -> el fader 1 mueve la pista 9");
        cs.handleMessage (MidiMessage::controllerEvent (1, 0x10, 0x05));  // V-Pot 1 a la derecha
        check (sess.getState().tracks[8].pan > 0.05f, "MCU: V-Pot = paneo");
        cs.handleMessage (MidiMessage::noteOn (1, 0x5E, (uint8) 127));
        cs.handleMessage (MidiMessage::noteOn (1, 0x5D, (uint8) 127));
        cs.handleMessage (MidiMessage::noteOn (1, 0x5E, (uint8) 0));      // soltar no cuenta
        check (plays == 1 && stops == 1, "MCU: transporte PLAY / STOP");
        check (std::abs (ControlSurface::faderToDb (ControlSurface::dbToFader (3.0f)) - 3.0f) < 0.1f
               && ControlSurface::faderToDb (0) < -90.0f, "MCU: curva del fader ida y vuelta");
    }

    // ---- HUI (Hito 18)
    {
        Session sess;
        sess.reset (sr, 12);
        ControlSurface cs (sess);
        cs.setProtocol (ControlSurface::hui);
        int plays = 0;
        cs.onPlay = [&] { ++plays; };
        const int v = ControlSurface::dbToFader (-6.0f);
        cs.handleMessage (MidiMessage::controllerEvent (1, 0x01, v >> 7));
        cs.handleMessage (MidiMessage::controllerEvent (1, 0x21, v & 0x7F));
        check (std::abs (sess.getState().tracks[1].volumeDb + 6.0f) < 0.3f, "HUI: fader 2 (CC 01/21) -> pista 2 a -6 dB");
        auto press = [&] (int zone, int port) {
            cs.handleMessage (MidiMessage::controllerEvent (1, 0x0F, zone));
            cs.handleMessage (MidiMessage::controllerEvent (1, 0x2F, 0x40 | port));
            cs.handleMessage (MidiMessage::controllerEvent (1, 0x0F, zone));
            cs.handleMessage (MidiMessage::controllerEvent (1, 0x2F, port)); // soltar
        };
        press (3, 2); press (4, 3); press (5, 7);
        check (sess.getState().tracks[3].mute && sess.getState().tracks[4].solo && sess.getState().tracks[5].armed, "HUI: MUTE / SOLO / REC por zona");
        press (0x0E, 4);
        check (plays == 1, "HUI: PLAY (zona 0E)");
        cs.handleMessage (MidiMessage::controllerEvent (1, 0x40, 0x45));
        check (sess.getState().tracks[0].pan > 0.05f, "HUI: V-Pot = paneo");
        press (0x0A, 3);
        check (cs.getBank() == 1, "HUI: banco >");
    }

    // ---- Exportar stems por pista (Hito 18): cada pista por separado y la suma = mezcla
    {
        Session sess;
        sess.reset (sr, 2);
        for (int t = 0; t < 2; ++t)
        {
            AudioBuffer<float> sig (2, (int) sr);
            for (int i = 0; i < sig.getNumSamples(); ++i)
                for (int ch = 0; ch < 2; ++ch)
                    sig.setSample (ch, i, 0.2f * std::sin ((float) i * (t == 0 ? 0.05f : 0.13f)));
            auto audio = sess.makeAudio (std::move (sig), sr, "s" + String (t));
            sess.modify ("clip", [audio, t] (SessionState& st) {
                Clip c;
                c.id = t + 1;
                c.audio = audio;
                c.start = 0.0;
                c.length = 1.0;
                st.tracks[(size_t) t].clips.push_back (c);
                st.tracks[(size_t) t].volumeDb = t == 0 ? -6.0f : 0.0f;
            });
        }
        auto mix = sess.renderOffline (0.0, 0.5, nullptr);
        auto a = sess.renderTrackOffline (0, 0.0, 0.5, nullptr);
        auto b = sess.renderTrackOffline (1, 0.0, 0.5, nullptr);
        float err = 0;
        for (int i = 0; i < mix.getNumSamples(); ++i)
            err = jmax (err, std::abs (a.getSample (0, i) + b.getSample (0, i) - mix.getSample (0, i)));
        check (a.getMagnitude (0, 0, a.getNumSamples()) > 0.05f && b.getMagnitude (0, 0, b.getNumSamples()) > 0.1f && err < 1e-4f,
               "Stems por pista: cada pista sola y la suma = mezcla (error " + String (err, 6) + ")");
    }

    {   // Pistas MIDI: eventos por bloque, grabacion desde el controlador y render de la sesion
        MidiClipData d;
        d.notes = { { 0.0, 0.5, 60, 100 }, { 0.25, 0.5, 64, 90 }, { 1.2, 0.5, 67, 80 } };
        // clip en 2 s, material desde 0.1 s, dura 1.0 s -> la nota de 0.0 no se dispara (empieza antes del recorte)
        MidiBuffer mb;
        midiclip::collectEvents (d, 2.0, 0.1, 1.0, 1000.0, 2000, 2000, mb);
        int ons = 0, offs = 0, onTime = -1, cutOff = -1;
        for (const auto m : mb)
        {
            if (m.getMessage().isNoteOn()) { ++ons; if (m.getMessage().getNoteNumber() == 64) onTime = m.samplePosition; }
            if (m.getMessage().isNoteOff()) { ++offs; if (m.getMessage().getNoteNumber() == 67) cutOff = m.samplePosition; }
        }
        // 64 suena en 2 + 0.25 - 0.1 = 2.15 s; 67 (1.2) queda fuera; 60 se apaga en 2.4 s; 64 en 2.65 s
        check (ons == 1 && offs == 2 && onTime == 150 && cutOff == -1, "Clip MIDI: eventos con recorte y desplazamiento (" + String (ons) + " on / " + String (offs) + " off)");
        MidiBuffer mb2;   // nota que pasa del final del clip: se apaga en el final
        midiclip::collectEvents (d, 0.0, 0.0, 1.0, 1000.0, 0, 1000, mb2);
        midiclip::collectEvents (d, 0.0, 0.0, 1.5, 1000.0, 1000, 1000, mb2);
        int off67 = -1;
        for (const auto m : mb2) if (m.getMessage().isNoteOff() && m.getMessage().getNoteNumber() == 67) off67 = m.samplePosition;
        check (off67 == 500, "Clip MIDI: la nota cortada por el final del clip se apaga en el final (" + String (off67) + ")");

        auto back = midiclip::fromString (midiclip::toString (d));
        check (back->notes.size() == 3 && back->notes[1].note == 64 && std::abs (back->notes[2].start - 1.2) < 1e-6, "Clip MIDI: guardar y leer notas");

        MidiRecorder rec;
        rec.start (10000.0, 8.0, 0.02);   // salida con 20 ms de latencia
        rec.add (MidiMessage::noteOn (1, 40, (uint8) 70), 10000.0 + 520.0);
        rec.add (MidiMessage::controllerEvent (1, 64, 127), 10000.0 + 600.0);
        rec.add (MidiMessage::noteOff (1, 40), 10000.0 + 700.0);   // sostenido por el pedal
        rec.add (MidiMessage::controllerEvent (1, 64, 0), 10000.0 + 1100.0);
        rec.add (MidiMessage::noteOn (1, 43, (uint8) 50), 10000.0 + 1200.0);
        auto take = rec.stop (8.0, 10.0);
        check (take->notes.size() == 2 && std::abs (take->notes[0].start - 0.5) < 1e-6 && std::abs (take->notes[0].length - 0.58) < 1e-6
                   && std::abs (take->notes[1].length - (10.0 - 8.0 - 1.18)) < 1e-6,
               "Grabacion MIDI: latencia descontada, pedal de sostenido y nota colgada cerrada al parar");
        seq::TimingCorrect tc; tc.division = seq::Division::q8; tc.swing = 50; tc.strength = 100;
        auto q = midiclip::quantize (*take, 8.0, 120.0, tc);   // 1/8 a 120 = 0.25 s
        check (std::abs (q->notes[0].start - 0.5) < 1e-6 && std::abs (q->notes[1].start - 1.25) < 1e-6, "Grabacion MIDI cuantizada con Timing Correct");

        // la sesion manda las notas del clip al rack de la pista MIDI y apaga todo al parar
        struct Probe : TrackInsertProcessor
        {
            int ons = 0, offs = 0, allOff = 0;
            void prepare (double, int) override {}
            void process (AudioBuffer<float>&, int) override {}
            bool isEmpty() const override { return false; }
            void processWithMidi (AudioBuffer<float>& b, int n, const MidiBuffer& m) override
            {
                for (const auto e : m)
                {
                    if (e.getMessage().isNoteOn()) ++ons;
                    if (e.getMessage().isNoteOff()) ++offs;
                    if (e.getMessage().isAllNotesOff()) ++allOff;
                }
                for (int i = 0; i < n; ++i) b.setSample (0, i, 0.25f), b.setSample (1, i, 0.25f);
            }
        };
        Session sess;
        sess.reset (1000.0, 1);
        sess.prepare (256);
        auto probe = std::make_shared<Probe>();
        const int uid = sess.getState().tracks[0].uid;
        sess.setInsertProcessor (uid, probe);
        sess.modify ("midi", [] (SessionState& st) {
            st.tracks[0].midi = true;
            Clip c;
            c.id = 1;
            auto md = std::make_shared<MidiClipData>();
            md->notes = { { 0.0, 0.2, 60, 100 }, { 0.5, 0.2, 62, 100 } };
            c.midi = md;
            c.start = 0.0;
            c.length = 1.0;
            st.tracks[0].clips.push_back (c);
        });
        AudioBuffer<float> out (2, 256);
        for (int64 p = 0; p < 1024; p += 256) { out.clear(); sess.renderBlock (out, 256, p); }
        out.clear();
        sess.renderIdle (out, 256);   // parada
        check (probe->ons == 2 && probe->offs == 2 && probe->allOff == 1 && out.getMagnitude (0, 0, 256) > 0.1f,
               "Pista MIDI: la sesion manda las notas al instrumento y al parar apaga todo (" + String (probe->ons) + "/" + String (probe->offs) + "/" + String (probe->allOff) + ")");
    }

    std::cout << std::endl << (failures == 0 ? "TODAS LAS PRUEBAS PASARON" : String (failures) + " PRUEBAS FALLARON") << std::endl;
    return failures == 0 ? 0 : 1;
}
