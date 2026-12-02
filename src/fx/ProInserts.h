#pragma once
#include "fx/NativeInsertBase.h"

namespace syntri::fx
{
    // ======================================================================
    /** Biquad RBJ en doble precision (sin asignaciones de memoria: apto para el hilo de audio). */
    struct RbjBiquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        inline float process (float x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return (float) y;
        }
        void reset() noexcept { z1 = z2 = 0; }
        /** type: 0 pico, 1 shelf grave, 2 shelf agudo, 3 paso alto, 4 paso bajo, 5 muesca, 6 paso banda, 7 inclinacion (tilt). */
        void design (int type, double sr, double f, double q, double gainDb);
        double magnitudeDb (double sr, double f) const;
        void copyCoeffs (const RbjBiquad& o) noexcept { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; }
    };

    /** EQ Pro: 8 bandas totalmente parametricas (estilo FabFilter Pro-Q) con pendientes de hasta
        48 dB/oct en los filtros, analizador de espectro y editor grafico. */
    class ProEq : public NativeInsert
    {
    public:
        static constexpr int numBands = 8;
        static juce::StringArray typeNames();
        static juce::StringArray slopeNames();
        ProEq();
        juce::AudioProcessorEditor* createEditor() override;

        /** Respuesta total (dB) a la frecuencia f con los parametros actuales (para la grafica). */
        double responseDb (double f) const;
        /** Espectro analizado (dB por bin, 0..N/2) - hilo de mensajes. */
        void getSpectrum (std::vector<float>& outDb);
        static juce::String bandId (int b, const char* what) { return "b" + juce::String (b + 1) + what; }

    private:
        static constexpr int maxSections = 4;      // 4 biquads = 48 dB/oct
        struct Band { std::array<RbjBiquad, maxSections> sec[2]; int numSec = 1; std::array<float, 6> last { -1, -1, -1, -1, -1, -1 }; };
        std::array<Band, numBands> bands;
        // analizador: anillo de muestras (mono, despues del EQ)
        static constexpr int fftOrder = 12, fftSize = 1 << fftOrder;
        std::array<float, fftSize * 2> ring {};
        std::atomic<int> ringPos { 0 };
        std::vector<float> smoothDb;
        void prepare() override;
        void process (juce::AudioBuffer<float>&) override;
        void designBand (int b, Band&, double sr) const;
        friend class ProEqEditor;
    };

    /** Compresor multibanda de 3 bandas (cruces Linkwitz-Riley de 24 dB/oct). */
    class MultibandComp : public NativeInsert
    {
    public:
        MultibandComp();

    private:
        juce::dsp::LinkwitzRileyFilter<float> lp1, hp1, lp2, hp2, ap;
        juce::AudioBuffer<float> low, mid, high, dryBuf;
        std::array<float, 3> env {};
        void prepare() override;
        void process (juce::AudioBuffer<float>&) override;
    };

    std::vector<InsertPreset> proInsertPresets (const juce::String& id);
}
