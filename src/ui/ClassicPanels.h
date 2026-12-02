#pragma once
#include "ui/EffectGraphs.h"

namespace syntri
{
    /** Grafica de curva con puntos equiespaciados arrastrables (Envelope, Pitch Bender, Filtro FFT,
        Distorsion, Brainwave...). Los puntos se guardan en parametros ocultos prefix0..prefixN-1. */
    class CurveGraph : public DialogGraph
    {
    public:
        enum class XAxis { time, logFreq, amplitude };
        CurveGraph (ParamDialog&, juce::String prefix, int count, XAxis, float yMin, float yMax, juce::String yUnit,
                    bool spline, double sampleRate = 44100.0);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent& e) override { drag (e); }
        void mouseDrag (const juce::MouseEvent& e) override { drag (e); }
        void mouseUp (const juce::MouseEvent&) override { dragging = -1; }

        static std::vector<float> pointsFrom (const ParamValues&, const juce::String& prefix, int count, float def);
        /** Linea guia opcional (p. ej. identidad en la distorsion). */
        bool showIdentity = false;

    private:
        juce::String prefix;
        int count;
        XAxis axis;
        float yMin, yMax;
        juce::String unit;
        bool spline;
        double sr;
        int dragging = -1;
        juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (36, 10).withTrimmedBottom (14); }
        float yToPix (float y, juce::Rectangle<float> r) const { return r.getBottom() - (y - yMin) / (yMax - yMin) * r.getHeight(); }
        void drag (const juce::MouseEvent&);
    };

    /** Campo de texto para los digitos DTMF (parametros ocultos d0..d63). */
    class DtmfPanel : public juce::Component
    {
    public:
        explicit DtmfPanel (ParamDialog&);
        void resized() override;
        static std::vector<int> codesFrom (const ParamValues&);
        static constexpr int maxDigits = 64;

    private:
        ParamDialog& dialog;
        juce::Label caption { {}, "Digitos a marcar (0-9 * # A-D, coma = pausa):" };
        juce::TextEditor editor;
    };

    /** Impulso cargado para la convolucion (compartido entre usos del dialogo). */
    juce::AudioBuffer<float>& convolutionImpulse();
    juce::String& convolutionImpulseName();

    class ImpulsePanel : public juce::Component, private juce::Timer
    {
    public:
        explicit ImpulsePanel (ParamDialog&);
        void resized() override;
        void paint (juce::Graphics&) override;

    private:
        ParamDialog& dialog;
        juce::TextButton loadBtn { "Cargar impulso (WAV/AIFF/FLAC)..." };
        std::unique_ptr<juce::FileChooser> chooser;
        juce::Label info;
        juce::AudioBuffer<float> shown;
        int lastSrc = -2;
        juce::String lastName;
        void timerCallback() override;
    };
}
