#pragma once
#include <JuceHeader.h>

/** ASISTENTE DE MEZCLA: escucha cada canal (renderizado sin tocar nada) y propone una mezcla de
    partida: volumen por papel (bombo, bajo, caja, charles, acordes, voz...), paneo, EQ (filtro de
    graves, limpieza de "barro", brillo) y compresion segun la dinamica. Es analisis de la senal con
    reglas de mezcla habituales, hecho en el propio programa (no usa internet ni servicios externos). */
namespace syntri::seq
{
    struct MixAnalysis
    {
        double rmsDb = -120, peakDb = -120, crestDb = 0, centroid = 0;
        double bands[6] {};   // fraccion de energia: <120, 120-300, 300-800, 800-4k, 4k-10k, >10k Hz
        bool silent = true;
    };

    struct MixSuggestion
    {
        int channel = -1;
        juce::String name, role;
        MixAnalysis a;
        float volFrom = 1, volTo = 1, panFrom = 0, panTo = 0;
        juce::String eqSpec, compSpec;   // "eq:hpf=...,m1Freq=..." / "comp:thresh=..." (vacio = nada)
        juce::StringArray notes;          // explicacion en palabras
    };

    /** Analiza un stem estereo (solo las partes que suenan). */
    MixAnalysis analyseStem (const juce::AudioBuffer<float>& stem, double sr);
    /** Papel del canal por su nombre y, si no se sabe, por su espectro. */
    juce::String guessRole (const juce::String& name, const MixAnalysis&);
    /** Propuesta para todos los canales. 'pans' de partida y volumenes actuales en las sugerencias. */
    void suggestMix (std::vector<MixSuggestion>& channels);
    /** Nivel objetivo (dB relativo) de cada papel. */
    double roleTargetDb (const juce::String& role);
}
