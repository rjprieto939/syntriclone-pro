#pragma once
#include "seq/SeqTypes.h"
#include <JuceHeader.h>

/** Generador de fills y redobles: patrones por "papel" (bombo, caja, toms, platos...) en una rejilla
    de pasos, presets de fabrica por estilo, presets propios guardados en disco y un generador
    aleatorio controlado. Los papeles se traducen a notas segun el destino (pads de la MPC,
    caja de ritmos nativa o mapa GM). */
namespace syntri::seq
{
    enum class DrumRole { kick, snare, rim, clap, closedHat, openHat, tomLow, tomMid, tomHigh, crash, ride, numRoles };
    juce::StringArray drumRoleNames();

    struct FillHit
    {
        int step = 0;
        DrumRole role = DrumRole::snare;
        int velocity = 100;
    };

    struct FillPattern
    {
        juce::String name, style;
        int stepsPerBeat = 4;   // 4 = semicorcheas, 8 = fusas, 6 = tresillos de semicorchea
        int beats = 4;          // duracion en negras
        std::vector<FillHit> hits;
        bool factory = true;
        int numSteps() const { return stepsPerBeat * beats; }
        juce::String toString() const;
        static FillPattern fromString (const juce::String&);
    };

    struct FillOptions
    {
        float crescendo = 0.0f;     // 0..1: la velocidad sube a lo largo del fill
        float humanize = 0.0f;      // 0..1: variacion de tiempo y velocidad
        bool crashAfter = true;     // plato al principio del siguiente compas
        float velocityScale = 1.0f;
        int seed = 1;
    };

    /** Como se traducen los papeles a notas MIDI. */
    enum class DrumMap { mpcPads, nativeDrumMachine, generalMidi };
    int noteForRole (DrumRole, DrumMap);
    /** Papel de una nota (inverso de noteForRole; -1 si no corresponde). */
    int roleForNote (int note, DrumMap);

    /** Notas del fill empezando en startTick (96 PPQ). crashTick < 0 = sin plato. */
    std::vector<Note> renderFill (const FillPattern&, const FillOptions&, juce::int64 startTick, DrumMap, juce::int64 crashTick = -1);

    /** Fill nuevo a partir de las notas existentes de una pista en [startTick, startTick + beats). */
    FillPattern captureFill (const std::vector<Note>&, juce::int64 startTick, int beats, int stepsPerBeat, DrumMap, const juce::String& name);

    /** Generador aleatorio controlado: estilo (0 redoble, 1 toms, 2 mixto, 3 trap, 4 latino), densidad 0..1. */
    FillPattern generateFill (int style, int beats, int stepsPerBeat, float density, int seed);
    juce::StringArray generatorStyles();

    /** Presets de fabrica por estilo. */
    std::vector<FillPattern> factoryFills();
    /** Presets de fabrica + propios (Presets/Fills/*.scfill). */
    std::vector<FillPattern> allFills();
    juce::File userFillDir();
    juce::File& fillRootOverride();
    bool saveUserFill (FillPattern);
    bool deleteUserFill (const juce::String& name);
}
