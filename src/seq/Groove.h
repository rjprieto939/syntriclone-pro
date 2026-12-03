#pragma once
#include "seq/SeqTypes.h"
#include <vector>

/** Plantillas de groove: desplazamiento (en ticks, con fraccion) y dinamica de cada paso de la rejilla.
    Se aplican al reproducir, sin tocar las notas guardadas (opcional por canal y por bloque de la Playlist). */
namespace syntri::seq
{
    struct Groove
    {
        juce::String name;
        juce::String description;
        int stepsPerBar = 16;            // 8 = corcheas, 16 = semicorcheas, 12 / 24 = tresillos
        int bars = 1;                    // compases de la plantilla (1 o 2)
        std::vector<float> offset;       // ticks (96 PPQ) por paso; positivo = tarde
        std::vector<float> velocity;     // multiplicador de velocidad por paso (1 = igual)
        int machinePPQ = 0;              // resolucion del secuenciador emulado (0 = sin limite)
        bool factory = false;

        int numSteps() const { return stepsPerBar * bars; }
        double gridTicks() const { return (double) ticksPerBar4_4 / stepsPerBar; }
        /** Swing equivalente (50 = recto) medido en los pasos pares de la plantilla. */
        float swingPercent() const;
    };

    struct GrooveSetting
    {
        int groove = -1;        // indice en la biblioteca (-1 = sin groove)
        float amount = 1.0f;    // 0..1 tiempo
        float velAmount = 0.5f; // 0..1 dinamica
    };

    /** Aplica el groove a un tick de patron. Devuelve el tick nuevo (con fraccion) y ajusta la velocidad. */
    double applyGroove (const Groove&, juce::int64 tick, float amount, float velAmount, int& velocity);

    /** Plantillas de fabrica: swing por porcentaje y aproximaciones de secuenciadores clasicos. */
    std::vector<Groove> factoryGrooves();
    /** Plantilla de swing clasico (porcentaje estilo MPC sobre corcheas o semicorcheas). */
    Groove swingGroove (const juce::String& name, float percent, int stepsPerBar, int machinePPQ);

    struct GrooveAnalysis
    {
        Groove groove;
        double bpm = 0;
        int bars = 0;
        int onsets = 0;
        float meanErrorMs = 0;      // desviacion media respecto a la rejilla recta
        std::vector<double> onsetTimes; // segundos
        juce::String report;
    };

    /** Analiza un loop de percusion: golpes, BPM, rejilla y desplazamiento/dinamica por paso.
        bpmHint = 0: automatico (el loop se supone de 1, 2, 4 u 8 compases de 4/4).
        stepsPerBar = 0: automatico (8, 16 o tresillos 12/24). */
    GrooveAnalysis analyzeLoop (const juce::AudioBuffer<float>&, double sampleRate, double bpmHint = 0.0, int stepsPerBar = 0);
    /** Instantes de ataque precisos (segundos) de un audio de percusion. */
    std::vector<std::pair<double, float>> detectOnsets (const juce::AudioBuffer<float>&, double sampleRate);
}
