// Graba en tiempo real lo que suena en las maquinas de estudio, directo a pistas del multipista: una pista estereo, una mono, o una por canal
// (cada salida separada de la maquina y cada maquina del estudio MIDI en la suya). Escribe a disco mientras graba y va ensenando la onda.
#pragma once
#include <JuceHeader.h>

namespace syntri
{
class MachineTake
{
public:
    enum Mode { stereo = 1, mono, perChannel };
    struct Source { int machine = -1, bus = 0; juce::String name; bool wide = true; };      // machine -1: la que se ve; bus 0: su mezcla
    struct Result { juce::String name; juce::AudioBuffer<float> audio; double rate = 44100; };

    MachineTake() { thread.startThread(); }
    ~MachineTake() { cancel(); thread.stopThread (4000); }

    /** Hilo de mensajes. Empieza a escribir con el primer sonido (mas de -50 dB). */
    bool start (Mode m, std::vector<Source> s, double sampleRate, juce::String& error)
    {
        cancel(); std::vector<std::unique_ptr<Lane>> made;
        for (auto& q : s)
        {
            auto l = std::make_unique<Lane>(); l->source = q; l->file = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("xstudio-toma", ".wav");
            juce::WavAudioFormat wav; auto out = l->file.createOutputStream(); if (out == nullptr) { error = "No puedo escribir la toma en " + l->file.getFullPathName(); return false; }
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (out.get(), sampleRate, q.wide ? 2u : 1u, 32, {}, 0)); if (w == nullptr) { error = "No puedo crear la toma"; return false; } out.release();
            l->writer = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (w.release(), thread, 1 << 17); l->writer->setDataReceiver (&l->wave); made.push_back (std::move (l));
        }
        scratch.setSize (2, 16384); const juce::SpinLock::ScopedLockType g (lock); lanes = std::move (made); mode = m; rate = sampleRate; written = 0; waiting = true; running = true; return true;
    }
    bool active() const { return running.load(); }
    bool isWaiting() const { return running.load() && waiting.load(); }
    double seconds() const { return (double) written.load() / juce::jmax (1.0, rate); }
    int count() const { return (int) lanes.size(); }
    const Source& source (int i) const { return lanes[(size_t) i]->source; }

    /** Hilo de audio: la maquina que se ve y, con el estudio MIDI, las demas (con su volumen). */
    void push (const juce::AudioBuffer<float>& main, juce::AudioProcessor* p, int n, const juce::AudioBuffer<float>* const* extra = nullptr, const float* gains = nullptr, const int* ids = nullptr, int extras = 0)
    {
        if (! running.load()) return; const juce::SpinLock::ScopedTryLockType g (lock); if (! g.isLocked() || ! running.load() || n > scratch.getNumSamples()) return;
        if (waiting.load()) { float top = main.getNumChannels() > 0 ? main.getMagnitude (0, n) : 0.0f; for (int e = 0; e < extras; ++e) top = juce::jmax (top, extra[e]->getMagnitude (0, n) * gains[e]); if (top < 0.003f) return; waiting = false; }
        for (auto& l : lanes)
        {
            scratch.clear (0, n); auto add = [&] (const juce::AudioBuffer<float>& b, int first, int channels, float gain) { if (channels < 1 || first >= b.getNumChannels()) return; for (int c = 0; c < 2; ++c) scratch.addFrom (c, 0, b, juce::jmin (b.getNumChannels() - 1, first + juce::jmin (c, channels - 1)), 0, n, gain); };
            const auto& s = l->source;
            if (mode != perChannel) { add (main, 0, juce::jmin (2, main.getNumChannels()), 1.0f); for (int e = 0; e < extras; ++e) add (*extra[e], 0, juce::jmin (2, extra[e]->getNumChannels()), gains[e]); }
            else if (s.machine < 0) { if (s.bus == 0 || p == nullptr) add (main, 0, juce::jmin (2, main.getNumChannels()), 1.0f); else if (auto* bus = p->getBus (false, s.bus); bus != nullptr && bus->isEnabled()) add (main, p->getChannelIndexInProcessBlockBuffer (false, s.bus, 0), bus->getNumberOfChannels(), 1.0f); }
            else for (int e = 0; e < extras; ++e) if (ids[e] == s.machine) add (*extra[e], 0, juce::jmin (2, extra[e]->getNumChannels()), gains[e]);
            if (! s.wide) { scratch.addFrom (0, 0, scratch, 1, 0, n); scratch.applyGain (0, 0, n, 0.5f); }
            l->writer->write (scratch.getArrayOfReadPointers(), n);
        }
        written += n;
    }

    /** Hilo de mensajes: para y devuelve cada pista (vacio si no sono nada). */
    std::vector<Result> finish()
    {
        running = false; std::vector<std::unique_ptr<Lane>> done; { const juce::SpinLock::ScopedLockType g (lock); done = std::move (lanes); lanes.clear(); }
        std::vector<Result> out; const bool any = written.load() > 0;
        for (auto& l : done)
        {
            l->writer.reset(); juce::WavAudioFormat wav;
            if (any) if (std::unique_ptr<juce::AudioFormatReader> r { wav.createReaderFor (l->file.createInputStream().release(), true) }; r != nullptr && r->lengthInSamples > 0)
            { Result x; x.name = l->source.name; x.rate = r->sampleRate; x.audio.setSize ((int) r->numChannels, (int) r->lengthInSamples); r->read (&x.audio, 0, x.audio.getNumSamples(), 0, true, true); out.push_back (std::move (x)); }
            l->file.deleteFile();
        }
        return out;
    }
    void cancel() { finish(); }

    /** Onda de la pista i hasta ahora: pico por pixel. */
    void draw (juce::Graphics& g, int i, juce::Rectangle<float> r, double pixelsPerSecond) const
    {
        if (i < 0 || i >= (int) lanes.size()) return; const auto& w = lanes[(size_t) i]->wave; const juce::ScopedLock l (w.lock); const double perPixel = rate / pixelsPerSecond / Wave::block; const auto clip = g.getClipBounds();
        for (int x = juce::jmax (0, clip.getX() - (int) r.getX()); x < juce::jmin ((int) r.getWidth(), clip.getRight() - (int) r.getX()); ++x)
        {
            float pk = 0; const auto a = (size_t) (x * perPixel), b = (size_t) juce::jmax ((double) a + 1, (x + 1) * perPixel); if (a >= w.peaks.size()) break; for (size_t k = a; k < juce::jmin (b, w.peaks.size()); ++k) pk = juce::jmax (pk, w.peaks[k]);
            const float h = juce::jmax (1.0f, juce::jmin (1.0f, pk) * r.getHeight() * 0.96f); g.fillRect (r.getX() + (float) x, r.getCentreY() - h / 2, 1.0f, h);
        }
    }
private:
    struct Wave : juce::AudioFormatWriter::ThreadedWriter::IncomingDataReceiver
    {
        static constexpr int block = 256; juce::CriticalSection lock; std::vector<float> peaks; float now = 0; int filled = 0;
        void reset (int, double, juce::int64) override { const juce::ScopedLock l (lock); peaks.clear(); now = 0; filled = 0; }
        void addBlock (juce::int64, const juce::AudioBuffer<float>& b, int start, int n) override { const juce::ScopedLock l (lock); for (int i = 0; i < n; ++i) { for (int c = 0; c < b.getNumChannels(); ++c) now = juce::jmax (now, std::abs (b.getSample (c, start + i))); if (++filled == block) { peaks.push_back (now); now = 0; filled = 0; } } }
    };
    struct Lane { Source source; juce::File file; Wave wave; std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer; };
    juce::TimeSliceThread thread { "Toma de maquinas" }; juce::SpinLock lock; std::vector<std::unique_ptr<Lane>> lanes; Mode mode = stereo; double rate = 44100; std::atomic<juce::int64> written { 0 }; std::atomic<bool> running { false }, waiting { false }; juce::AudioBuffer<float> scratch;
};
}
