#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <vector>

/** Afinacion vocal en tiempo real:
      - deteccion de f0 con YIN (sobre la senal diezmada x2, cada 256 muestras)
      - correccion a la escala (tonica C-B, cromatica / mayor / menor natural / armonica / dorica / pentatonicas)
        con Retune Speed (0 ms = efecto robotico), Humanize (las notas largas quedan mas naturales) y cantidad
      - desplazamiento de tono TD-PSOLA (granos sincronos con el periodo: conserva los formantes) y
        Formant Shift independiente (los granos se leen comprimidos o estirados)
    Latencia fija de 20 ms (se informa al host). Sin reservas de memoria en el proceso. */
namespace vs
{
    class PitchCorrector
    {
    public:
        static juce::StringArray scaleNames();
        void prepare (double sampleRate);
        void reset();
        struct Settings { int key = 0, scale = 0; float speedMs = 20, humanize = 0, formantSemis = 0, amount = 1; float minHz = 75, maxHz = 1000; bool enabled = true; };
        void set (const Settings& s) { st = s; }
        /** Mono: procesa x en su sitio (con la latencia fija). */
        void process (float* x, int n);
        int latencySamples() const { return latency; }

        // medidor de afinacion
        std::atomic<float> detectedHz { 0 }, detectedMidi { 0 }, correctionCents { 0 }, targetMidi { 0 };
        std::atomic<bool> voiced { false };

    private:
        double sr = 44100;
        int latency = 882;
        static constexpr int ringSize = 16384, ringMask = ringSize - 1;
        std::array<float, ringSize> in {}, acc {};
        juce::int64 n = 0;              // muestras escritas
        double nextMark = 0;            // siguiente marca de sintesis (tiempo absoluto)
        double lastEpoch = 0;           // ultima marca de analisis usada
        double T0 = 400;                // periodo detectado (muestras)
        double shiftSemis = 0, shiftTarget = 0, shiftNow = 0;
        int hopCount = 0, sameNoteHops = 0;
        float currentTarget = -1;
        bool isVoiced = false;
        std::array<float, 2048> dec {};  // ventana diezmada para YIN
        std::array<float, 1024> yinBuf {};
        Settings st;
        void analyse();
        void placeGrains();
        float chooseTarget (float midi);
    };
}
