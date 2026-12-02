#pragma once
// Algoritmos DSP de los efectos clasicos de Cool Edit Pro 2.1 (Hito 11).
// Recreaciones propias a partir del comportamiento documentado de cada efecto.
#include <JuceHeader.h>
#include <functional>
#include <vector>

namespace syntri::dsp::classic
{
    using Progress = std::function<bool (double)>;

    // ----------------------------------------------------------------- utilidades
    /** Biquad directo forma II transpuesta (coeficientes normalizados, a0 = 1). */
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double z1 = 0, z2 = 0;
        inline float process (float x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return (float) y;
        }
        void reset() noexcept { z1 = z2 = 0; }
        void setPeak (double sr, double f, double q, double gainDb);
        void setBandPass (double sr, double f, double q);
        void setLowPass (double sr, double f, double q);
        void setHighPass (double sr, double f, double q);
        /** Respuesta en magnitud (lineal) a la frecuencia f. */
        double magnitude (double sr, double f) const;
    };

    /** Convolucion rapida (FFT, solapar-sumar). Devuelve x * h con longitud n + m - 1. */
    std::vector<float> fftConvolve (const float* x, int n, const float* h, int m, const Progress& progress = {});

    /** Interpolacion de una curva de puntos equiespaciados (0..1) con spline monotona. */
    float curveAt (const std::vector<float>& pts, float t);

    // ----------------------------------------------------------------- Amplitud
    /** Mezclador de canales: cada salida es una mezcla (en %) de L y R, con inversion opcional. */
    void channelMixer (juce::AudioBuffer<float>&, float llPct, float lrPct, float rlPct, float rrPct, bool invL, bool invR);
    /** Envolvente de amplitud: puntos equiespaciados en el tiempo (ganancia lineal, 1 = 100 %). */
    void envelope (juce::AudioBuffer<float>&, const std::vector<float>& gains, bool spline);
    /** Pan/Expand: desplaza el centro (canal M) y escala la anchura estereo (canal S). */
    void panExpand (juce::AudioBuffer<float>&, float centerPan, float expandPct);

    // ----------------------------------------------------------------- Retardos
    struct Tap { float ms = 0, gainDb = -6, pan = 0; bool enabled = false; };
    void multiTapDelay (juce::AudioBuffer<float>&, double sr, const std::vector<Tap>&, float feedbackPct,
                        float lowpassHz, float dryPct, float wetPct);

    struct Room
    {
        float width = 8, length = 10, height = 3;     // metros
        float absorption = 0.3f;                      // 0..1 por reflexion
        float srcX = 0.3f, srcY = 0.3f;               // posicion relativa 0..1
        float micX = 0.6f, micY = 0.7f, micSpread = 1.0f; // microfonos (relativo) y separacion (m)
        int order = 3;                                // reflexiones maximas por trayecto
    };
    /** Respuesta al impulso de una sala rectangular (metodo de imagenes). */
    void roomImpulse (const Room&, double sr, std::vector<float>& left, std::vector<float>& right);
    void echoChamber (juce::AudioBuffer<float>&, double sr, const Room&, float dryPct, float wetPct, const Progress&);

    struct FullReverbSettings
    {
        float decaySec = 2.0f, preDelayMs = 20.0f, diffusion = 0.7f, hfDampHz = 6000.0f, lowCutHz = 80.0f;
        float roomSize = 0.6f;        // 0..1 (tamano de la sala para las primeras reflexiones)
        float earlyPct = 30.0f, tailPct = 35.0f, dryPct = 90.0f;
        float width = 1.0f;
    };
    void fullReverb (juce::AudioBuffer<float>&, double sr, const FullReverbSettings&, const Progress&);

    void sweepingPhaser (juce::AudioBuffer<float>&, double sr, int stages, float rateHz, float minHz, float maxHz,
                         float feedbackPct, float mixPct, float stereoPhaseDeg, bool sineLfo);

    // ----------------------------------------------------------------- Filtros
    struct DynEqSettings
    {
        float freq = 3000, q = 2, thresholdDb = -30, ratio = 3, rangeDb = 12, attackMs = 5, releaseMs = 80;
        bool boost = false;   // false: recorta la banda cuando supera el umbral; true: la realza
    };
    void dynamicEq (juce::AudioBuffer<float>&, double sr, const DynEqSettings&);

    /** Filtro FFT (FIR de fase lineal) a partir de una curva en dB sobre frecuencias logaritmicas 20 Hz..Nyquist. */
    void fftFilter (juce::AudioBuffer<float>&, double sr, const std::vector<float>& curveDb, int fftOrder, const Progress&);
    /** Respuesta (dB) de la curva del filtro FFT a la frecuencia f. */
    float fftFilterCurveDb (const std::vector<float>& curveDb, double f, double sr);

    struct Notch { float freq = 1000; bool enabled = false; };
    void notchFilter (juce::AudioBuffer<float>&, double sr, const std::vector<Notch>&, float attenuationDb, float q, bool doubleStage);

    enum class Family { butterworth = 0, chebyshev, bessel };
    enum class Response { lowPass = 0, highPass, bandPass, bandStop };
    /** Disena un filtro cientifico como cascada de biquads (transformacion bilineal con pre-warping). */
    std::vector<Biquad> designScientific (Family, Response, int order, double sr, double f1, double f2, double rippleDb);
    void scientificFilter (juce::AudioBuffer<float>&, double sr, Family, Response, int order, double f1, double f2,
                           double rippleDb, float gainDb);

    // ----------------------------------------------------------------- Restauracion
    /** Eliminador de clics y pops: deteccion por error de prediccion lineal y reconstruccion AR. Devuelve el numero de clics. */
    int clickPopEliminator (juce::AudioBuffer<float>&, double sr, float sensitivity, float maxClickMs, const Progress&);
    /** Restauracion de recortes: reconstruye tramos saturados con spline cubica. Devuelve tramos reparados. */
    int clipRestoration (juce::AudioBuffer<float>&, float thresholdPct, int minRun, float attenuateDb);
    /** Reduccion de siseo: puerta espectral con piso de ruido estimado automaticamente. */
    void hissReduction (juce::AudioBuffer<float>&, double sr, float reductionDb, float floorOffsetDb, float cutoffHz,
                        int fftOrder, const Progress&);

    // ----------------------------------------------------------------- Tiempo / tono
    /** Pitch Bender: cambio de tono variable (tipo cinta) segun una curva en semitonos. */
    juce::AudioBuffer<float> pitchBend (const juce::AudioBuffer<float>&, const std::vector<float>& semitoneCurve);

    struct DopplerSettings
    {
        int path = 0;               // 0 recta, 1 circular
        float distance = 10;        // distancia minima (recta) o radio (circular), metros
        float speed = 30;           // m/s
        float passPoint = 0.5f;     // momento de maxima cercania (0..1)
        float angle = 0;            // grados (direccion de la recta / inicio del circulo)
        bool adjustVolume = true, adjustPan = true;
    };
    void doppler (juce::AudioBuffer<float>&, double sr, const DopplerSettings&);

    // ----------------------------------------------------------------- Especiales
    struct BrainwaveSettings
    {
        std::vector<float> freqCurve { 10.0f, 10.0f };   // Hz a lo largo de la seleccion
        float intensity = 0.6f;     // profundidad de paneo
        float centering = 0.0f;     // -1..1
        bool binaural = false;      // anade tono binaural
        float carrierHz = 200;
        float toneDb = -18;
    };
    void brainwave (juce::AudioBuffer<float>&, double sr, const BrainwaveSettings&);

    void convolve (juce::AudioBuffer<float>&, const juce::AudioBuffer<float>& impulse, float mixPct, float gainDb,
                   bool normalizeImpulse, const Progress&);
    /** Impulsos sinteticos de fabrica para la convolucion. */
    juce::AudioBuffer<float> syntheticImpulse (int type, double sr);
    juce::StringArray syntheticImpulseNames();

    /** Distorsion por curva de transferencia (amplitud de entrada 0..1 -> salida 0..1). */
    void distortion (juce::AudioBuffer<float>&, const std::vector<float>& transfer, float driveDb, float bias, float outDb,
                     float mixPct);

    struct VocoderSettings
    {
        int carrier = 1;            // 0 canal derecho, 1 sierra, 2 ruido, 3 pulso, 4 acorde
        float carrierHz = 110;
        int bands = 16;
        float bandwidth = 1.0f;     // en bandas
        float attackMs = 5, releaseMs = 40;
        float mixPct = 100, outDb = 0;
    };
    void vocoder (juce::AudioBuffer<float>&, double sr, const VocoderSettings&, const Progress&);

    // ----------------------------------------------------------------- Generadores
    /** Codigos: 0-9 digitos, 10 '*', 11 '#', 12-15 A-D, 16 pausa. */
    juce::AudioBuffer<float> dtmf (double sr, int channels, const std::vector<int>& codes, float toneMs, float gapMs,
                                   float ampDb, float twistDb);
    int dtmfCode (juce::juce_wchar);
    juce::juce_wchar dtmfChar (int code);

    struct MusicSettings
    {
        int root = 0, octave = 4, scale = 0, pattern = 0, notes = 16, waveform = 0;
        float bpm = 120, noteBeats = 0.5f, attackMs = 5, releaseMs = 120, ampDb = -9, legato = 0.9f;
        int seed = 1;
    };
    juce::AudioBuffer<float> music (double sr, int channels, const MusicSettings&);
    juce::StringArray musicScaleNames();
}
