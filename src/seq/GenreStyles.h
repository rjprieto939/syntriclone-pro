#pragma once
#include "seq/Sequencer.h"
#include "seq/SongStructures.h"

/** Estilos por genero para el Channel Rack: kit de bateria, ritmo, bajo, acordes / teclas, una
    tercera parte (metales, organo, cuerdas...), tempo, swing, tonalidad, efectos por canal y la
    estructura de la cancion en la Playlist (intro, versos, coros, puente... con variaciones del
    patron por seccion). Son puntos de partida "al estilo de" cada genero o escena, escritos aqui
    mismo: no contienen grabaciones, melodias ni letras de nadie. */
namespace syntri::seq
{
    struct GenrePart
    {
        juce::String name;         // nombre del canal ("Bajo", "Piano", "Metales"...)
        juce::String instrument;   // "tipo|preset" (varios separados por ';' = alternativas por orden)
        juce::String pattern;      // pasos (16 por compas): ver GenreStyles.cpp
        juce::String fx;           // efectos: "id:param=valor,param=valor;id2..." (tiempos "d8" = corchea con puntillo...)
        int octave = 0;            // desplazamiento en octavas
        float volume = 0.8f;
        float pan = 0.0f;
        /** Variaciones del patron en las que suena: B base (versos), I intro / outro, C coro, X puente / break. */
        juce::String sections = "BC";
    };

    struct GenreStyle
    {
        juce::String family, name, hint;
        double bpm = 120.0;
        int swing = 50;            // 50 = recto ... 75 (se aplica a las semicorcheas pares)
        juce::String kit;          // "latin:N", "acoustic:N", "classic:N", "dm:tipo|preset", "" = sin bateria
        std::vector<std::pair<juce::String, juce::String>> drums;  // papel, pasos
        juce::String drumFx;       // efectos del canal de pads
        int key = 0;               // 0 = Do ... 11 = Si
        juce::String chords;       // grados en numeros romanos, uno por compas ("i bVI bIII bVII"); "/" divide el compas
        std::vector<GenrePart> parts;  // bajo, teclas, guitarras, metales, cuerdas... (todos los instrumentos del estilo)
        juce::String structure;    // nombre de la estructura de fabrica
        juce::String masterFx;
    };

    /** Todos los estilos de fabrica (ordenados por familia). */
    const std::vector<GenreStyle>& genreStyles();
    juce::StringArray genreFamilies();

    struct GenreApplyOptions
    {
        int bank = 0;              // banco de pads donde se carga el kit (A-D)
        bool drums = true, instruments = true;
        bool song = true;          // crear el arreglo en la Playlist
        bool replaceSong = true;   // reemplazar la cancion (si no, se anade al final)
        bool setTempo = true;
        int transpose = 0;         // semitonos respecto a la tonalidad del estilo
    };

    struct GenreApplyResult
    {
        bool ok = false;
        juce::String error;
        std::vector<int> sequences;                // patrones creados (base, intro, coro, break)
        std::vector<int> channels;                 // canales creados (uno por instrumento del estilo)
        std::vector<std::pair<int, juce::String>> fx;   // (canal 0..63 o 64 = maestro, "id:param=valor,...")
        int songBars = 0;
    };

    /** Crea el beat del estilo: patrones nuevos, canales, kit y arreglo. Hilo de mensajes. Los efectos
        no se insertan aqui (no hay racks en el motor): se devuelven en fx para que la ventana los anada. */
    GenreApplyResult applyGenreStyle (SequencerEngine&, const GenreStyle&, const GenreApplyOptions&);

    /** Notas de un acorde en grados romanos (relativo a la escala mayor de la tonica); vacio si no se entiende. */
    std::vector<int> parseRomanChord (const juce::String& token, int key, int& rootPc);
}
