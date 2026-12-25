// Recrear una cancion: de una grabacion del usuario (entera o ya separada en pistas) a un proyecto con las mismas notas, el mismo momento y los
// sonidos mas parecidos de sus carpetas, de su paquete y de las maquinas emuladas. Deja un informe, los MIDI y los sonidos elegidos en una carpeta.
#pragma once
#include <JuceHeader.h>
#include "core/Listen.h"
#include "core/SoundPack.h"

class Recreator final : public juce::Thread
{
public:
    struct Match { juce::String label; std::string source; juce::File file; float score = 0; kingston::Sample sample; float gain = 1; };      // source: sonido de la Kingston; o un archivo del usuario
    struct Track { juce::String name; bool bass = false; std::vector<kingston::SongNote> notes; std::vector<Match> top; float rms = 0; bool chords = false; };
    juce::File input, library; std::vector<juce::File> folders; std::shared_ptr<kingston::SoundPack> pack; std::shared_ptr<const kingston::SampleBank> bank;
    // resultado
    juce::String title, error, report; kingston::SongMap map; std::vector<Match> hits[kingston::kHitKinds]; float hitPeak[kingston::kHitKinds] {}; std::vector<Track> tracks; juce::File out; std::atomic<bool> done { false };

    Recreator() : juce::Thread ("Recrear cancion") {} ~Recreator() override { signalThreadShouldExit(); wake.signal(); stopThread (30000); }
    juce::String now() { const juce::ScopedLock l (cs); return text; } void run() override; static const char* kindName (int k) { static const char* const n[] = { "Bombo", "Caja", "Hat", "Hat Abierto", "Tom y percusion" }; return n[k]; }
private:
    juce::CriticalSection cs; juce::String text; juce::WaitableEvent wake; juce::AudioFormatManager formats; void tell (const juce::String& t) { const juce::ScopedLock l (cs); text = t; }
    bool read (const juce::File&, std::vector<float>&, double& rate, double seconds); juce::var ask (const juce::String& method, const juce::var& params, juce::String& err); bool separate (juce::Array<juce::File>&); void matchHits (const std::vector<float>& drums, double rate); void matchTone (Track&, const std::vector<float>&, double rate); void write(); std::vector<kingston::SongNote> fromMidi (const juce::File&);
};
