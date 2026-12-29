// Graba en tiempo real lo que suena en las maquinas de estudio para llevarlo luego al multipista (boton EXPORTAR): una pista estereo, una mono, o una por canal
// (cada salida separada de la maquina y cada maquina del estudio MIDI en la suya). Escribe a disco mientras graba; cada toma es una carpeta con un WAV por pista y ahi espera, tambien al cerrar el programa.
#pragma once
#include <JuceHeader.h>

namespace syntri
{
class MachineTake
{
public:
    enum Mode { stereo = 1, mono, perChannel };
    struct Source { int machine = -1, bus = 0; juce::String name; bool wide = true, spare = false; };      // spare: la mezcla, por si las salidas separadas no llevan nada      // machine -1: la que se ve; bus 0: su mezcla
    static juce::File folder() { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("XStudio Suite").getChildFile ("Tomas"); }
    /** Borra una toma. Solo carpetas de dentro de la de tomas: nunca otra cosa, ni una ruta vacia. */
    static void remove (const juce::File& d) { if (d.getFullPathName().isNotEmpty() && d.getParentDirectory() == folder() && d.isDirectory()) d.deleteRecursively(); }
    static juce::Array<juce::File> pending() { juce::Array<juce::File> r; if (folder().isDirectory()) for (auto& d : folder().findChildFiles (juce::File::findDirectories, false)) if (! d.getFileName().startsWith ("grabando") && tracksOf (d).size() > 0) r.add (d); r.sort(); return r; }
    static juce::Array<juce::File> tracksOf (const juce::File& take) { auto r = take.findChildFiles (juce::File::findFiles, false, "*.wav"); r.sort(); return r; }

    MachineTake() { thread.startThread(); }
    ~MachineTake() { finish(); thread.stopThread (4000); }

    /** Hilo de mensajes. Empieza a escribir con el primer sonido (mas de -50 dB). */
    bool start (Mode m, std::vector<Source> s, double sampleRate, juce::String& error)
    {
        cancel(); std::vector<std::unique_ptr<Lane>> made; dir = folder().getNonexistentChildFile ("grabando " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M.%S"), {}); if (dir.createDirectory().failed()) { error = "No puedo crear " + dir.getFullPathName(); return false; }
        for (auto& q : s)
        {
            auto l = std::make_unique<Lane>(); l->source = q; l->file = dir.getChildFile (juce::String ((int) made.size() + 1).paddedLeft ('0', 2) + " " + juce::File::createLegalFileName (q.name) + ".wav");
            juce::WavAudioFormat wav; auto out = l->file.createOutputStream(); if (out == nullptr) { error = "No puedo escribir la toma en " + l->file.getFullPathName(); return false; }
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (out.get(), sampleRate, q.wide ? 2u : 1u, 32, {}, 0)); if (w == nullptr) { error = "No puedo crear la toma"; return false; } out.release();
            l->writer = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (w.release(), thread, 1 << 17); made.push_back (std::move (l));
        }
        scratch.setSize (2, 16384); const juce::SpinLock::ScopedLockType g (lock); lanes = std::move (made); mode = m; rate = sampleRate; written = 0; heard = 0; waiting = true; running = true; return true;
    }
    bool active() const { return running.load(); }
    bool isWaiting() const { return running.load() && waiting.load(); }
    double seconds() const { return (double) written.load() / juce::jmax (1.0, rate); }
    double silence() const { return (double) (written.load() - heard.load()) / juce::jmax (1.0, rate); }      // lo que lleva callada
    int count() const { return (int) lanes.size(); }
    const Source& source (int i) const { return lanes[(size_t) i]->source; }

    /** Hilo de audio: la maquina que se ve y, con el estudio MIDI, las demas (con su volumen). */
    void push (const juce::AudioBuffer<float>& main, juce::AudioProcessor* p, int n, const juce::AudioBuffer<float>* const* extra = nullptr, const float* gains = nullptr, const int* ids = nullptr, int extras = 0)
    {
        if (! running.load()) return; const juce::SpinLock::ScopedTryLockType g (lock); if (! g.isLocked() || ! running.load() || n > scratch.getNumSamples()) return;
        if (waiting.load()) { float top = main.getNumChannels() > 0 ? main.getMagnitude (0, n) : 0.0f; for (int e = 0; e < extras; ++e) top = juce::jmax (top, extra[e]->getMagnitude (0, n) * gains[e]); if (top < 0.003f) return; waiting = false; }
        { float now = main.getNumChannels() > 0 ? main.getMagnitude (0, n) : 0.0f; for (int e = 0; e < extras; ++e) now = juce::jmax (now, extra[e]->getMagnitude (0, n) * gains[e]); if (now > 0.0015f) heard = written.load() + n; }
        for (auto& l : lanes)
        {
            scratch.clear (0, n); auto add = [&] (const juce::AudioBuffer<float>& b, int first, int channels, float gain) { if (channels < 1 || first >= b.getNumChannels()) return; for (int c = 0; c < 2; ++c) scratch.addFrom (c, 0, b, juce::jmin (b.getNumChannels() - 1, first + juce::jmin (c, channels - 1)), 0, n, gain); };
            const auto& s = l->source;
            if (mode != perChannel) { add (main, 0, juce::jmin (2, main.getNumChannels()), 1.0f); for (int e = 0; e < extras; ++e) add (*extra[e], 0, juce::jmin (2, extra[e]->getNumChannels()), gains[e]); }
            else if (s.machine < 0) { if (s.bus == 0 || p == nullptr) add (main, 0, juce::jmin (2, main.getNumChannels()), 1.0f); else if (auto* bus = p->getBus (false, s.bus); bus != nullptr && bus->isEnabled()) add (main, p->getChannelIndexInProcessBlockBuffer (false, s.bus, 0), bus->getNumberOfChannels(), 1.0f); }
            else for (int e = 0; e < extras; ++e) if (ids[e] == s.machine) add (*extra[e], 0, juce::jmin (2, extra[e]->getNumChannels()), gains[e]);
            if (! s.wide) { scratch.addFrom (0, 0, scratch, 1, 0, n); scratch.applyGain (0, 0, n, 0.5f); }
            l->top = juce::jmax (l->top, scratch.getMagnitude (0, 0, n), s.wide ? scratch.getMagnitude (1, 0, n) : 0.0f); l->writer->write (scratch.getArrayOfReadPointers(), n);
        }
        written += n;
    }

    /** Hilo de mensajes: para y cierra los WAV. Devuelve la carpeta de la toma (vacia si no sono nada). Las pistas mudas de una toma por canales se quitan. */
    juce::File finish()
    {
        running = false; std::vector<std::unique_ptr<Lane>> done; { const juce::SpinLock::ScopedLockType g (lock); done = std::move (lanes); lanes.clear(); } if (done.empty()) return {};
        const bool any = written.load() > 0; int kept = 0; bool split = false; for (auto& l : done) split = split || (l->source.machine < 0 && l->source.bus > 0 && l->top > 1.0e-4f); for (auto& l : done) if (l->source.spare && split) l->top = 0;
        for (auto& l : done) { l->writer.reset(); if (any && (done.size() == 1 || l->top > 1.0e-5f)) ++kept; else l->file.deleteFile(); }
        if (kept == 0) { remove (dir); return {}; } auto end = folder().getNonexistentChildFile (dir.getFileName().fromFirstOccurrenceOf (" ", false, false), {}, false); return dir.moveFileTo (end) ? end : dir;
    }
    void cancel() { remove (finish()); }
private:
    struct Lane { Source source; juce::File file; float top = 0; std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer; };
    juce::TimeSliceThread thread { "Toma de maquinas" }; juce::SpinLock lock; std::vector<std::unique_ptr<Lane>> lanes; Mode mode = stereo; double rate = 44100; std::atomic<juce::int64> written { 0 }, heard { 0 }; std::atomic<bool> running { false }, waiting { false }; juce::AudioBuffer<float> scratch; juce::File dir;
};
}
