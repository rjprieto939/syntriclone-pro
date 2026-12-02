#pragma once
#include "seq/MusicTools.h"

/** Acordes: deteccion, correccion (a la escala o al acorde mas cercano) y generador de progresiones MIDI. */
namespace syntri::seq
{
    struct ChordQuality { const char* name; const char* suffix; std::vector<int> intervals; };
    const std::vector<ChordQuality>& chordQualities();

    struct ChordInfo
    {
        int root = -1;            // clase de altura 0..11 (-1 = sin acorde)
        int quality = 0;          // indice en chordQualities()
        int bass = -1;            // clase de altura del bajo (para inversiones)
        float cost = 0.0f;
        bool valid() const noexcept { return root >= 0; }
        juce::String name() const; // p. ej. "Lam7", "Do/Mi"
    };

    /** Reconoce el acorde formado por un conjunto de notas MIDI. */
    ChordInfo detectChord (const std::vector<int>& notes);

    enum class ChordFix
    {
        diatonicTriads = 0,   // acorde diatonico (triada) de la escala mas cercano
        diatonicSevenths,     // acorde diatonico de septima mas cercano
        nearestAny,           // acorde mas cercano de cualquier tipo/tonica (sin escala)
        cleanDetected         // conserva el acorde detectado y quita las notas falsas
    };
    juce::StringArray chordFixNames();

    /** Corrige un acorde: devuelve las notas movidas lo minimo posible hacia el acorde elegido. */
    std::vector<int> correctChord (const std::vector<int>& notes, ChordFix mode, int keyRoot, int scaleIndex, ChordInfo* chosen = nullptr);

    /** Agrupa las notas que empiezan casi a la vez (tolerancia en ticks) y corrige cada grupo de 2+ notas.
        Las notas sueltas se ajustan a la escala (salvo en modo nearestAny). Devuelve los acordes corregidos. */
    int correctChordsInTrack (std::vector<Note>& notes, ChordFix mode, int keyRoot, int scaleIndex, int toleranceTicks = 12,
                              const std::function<bool (const Note&)>& selected = {});

    /** Acordes presentes en una pista: (tick, acorde) por cada grupo de 2+ notas simultaneas. */
    std::vector<std::pair<juce::int64, ChordInfo>> chordsInTrack (const std::vector<Note>& notes, int toleranceTicks = 12);

    // ------------------------------------------------------------------ Generador de acordes
    struct Progression { const char* name; std::vector<int> degrees; bool minorKey; };
    const std::vector<Progression>& progressions();
    juce::StringArray chordRhythmNames();
    juce::StringArray voicingNames();

    struct ChordGenParams
    {
        int root = 0, scale = 1, progression = 0;
        int bars = 4, chordsPerBar = 1;
        int extension = 0;        // 0 triada, 1 septima, 2 novena, 3 sus4, 4 power (quinta)
        int voicing = 0;          // 0 cerrado, 1 abierto, 2 drop 2, 3 amplio (2 octavas)
        int rhythm = 0;           // indice de chordRhythmNames()
        int octave = 4;
        bool voiceLeading = true; // inversiones para mover las voces lo minimo
        bool addBass = false;     // tonica una octava abajo
        int velocity = 96;
    };
    /** Acorde diatonico (grado 0-based) de la escala apilando terceras. */
    std::vector<int> diatonicChord (int degree, int keyRoot, int scaleIndex, int extension, int octave);
    std::vector<Note> generateChords (const ChordGenParams&, int beatsPerBar = 4);
}
