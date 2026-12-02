#pragma once
#include "ui/ParamDialog.h"
#include "dsp/Processors.h"

namespace syntri
{
    /** Base: componente grafico vinculado a un ParamDialog; se refresca leyendo sus valores. */
    class DialogGraph : public juce::Component, private juce::Timer
    {
    public:
        explicit DialogGraph (ParamDialog& d) : dialog (d) { startTimerHz (25); }

    protected:
        ParamDialog& dialog;
        ParamValues last;
        virtual void valuesChanged() { repaint(); }

        // Utilidades de ejes
        static float freqToX (float f, juce::Rectangle<float> r)
        {
            return r.getX() + r.getWidth() * (std::log10 (juce::jlimit (20.0f, 22000.0f, f)) - std::log10 (20.0f))
                                  / (std::log10 (22000.0f) - std::log10 (20.0f));
        }
        static float xToFreq (float x, juce::Rectangle<float> r)
        {
            const float t = (x - r.getX()) / r.getWidth();
            return std::pow (10.0f, std::log10 (20.0f) + t * (std::log10 (22000.0f) - std::log10 (20.0f)));
        }
        static void drawFreqGrid (juce::Graphics&, juce::Rectangle<float> r, float dbRange);

    private:
        void timerCallback() override
        {
            auto v = dialog.getValues();
            if (v != last)
            {
                last = v;
                valuesChanged();
            }
        }
    };

    /** Grafica interactiva del ecualizador parametrico: arrastra nodos (frecuencia/ganancia), rueda = Q. */
    class ParametricEqGraph : public DialogGraph
    {
    public:
        ParametricEqGraph (ParamDialog& d, double sampleRate) : DialogGraph (d), sr (sampleRate) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override { dragNode = -1; }
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;

        static std::vector<dsp::EqBand> bandsFromValues (const ParamValues&);

    private:
        double sr;
        int dragNode = -1;
        static constexpr float range = 24.0f;
        juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (34, 12).withTrimmedBottom (8); }
        int nodeAt (juce::Point<float>) const;
        juce::Point<float> nodePos (int node) const;
        static juce::String freqId (int node), gainId (int node);
    };

    /** Ecualizador grafico (10/20/30 bandas): banco de faders verticales + curva resultante. */
    class GraphicEqGraph : public DialogGraph
    {
    public:
        GraphicEqGraph (ParamDialog& d, double sampleRate) : DialogGraph (d), sr (sampleRate) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent& e) override { drag (e); }
        void mouseDrag (const juce::MouseEvent& e) override { drag (e); }
        void mouseDoubleClick (const juce::MouseEvent&) override;

        static int numBandsFromValues (const ParamValues& v);
        static float rangeFromValues (const ParamValues& v);

    private:
        double sr;
        void drag (const juce::MouseEvent&);
        juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (30, 10).withTrimmedBottom (14); }
    };

    /** Curva de transferencia de Dynamics Processing con nodos arrastrables. */
    class DynamicsGraph : public DialogGraph
    {
    public:
        explicit DynamicsGraph (ParamDialog& d) : DialogGraph (d) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override { dragNode = -1; }

        static dsp::DynamicsCurve curveFromValues (const ParamValues&);

    private:
        int dragNode = -1;
        int lastPreset = -1;
        void valuesChanged() override;
        juce::Rectangle<float> plot() const
        {
            auto r = getLocalBounds().toFloat().reduced (36, 14);
            const float s = juce::jmin (r.getWidth(), r.getHeight());
            return r.withSizeKeepingCentre (s, s);
        }
        juce::Point<float> toScreen (float inDb, float outDb) const;
        juce::Point<float> nodePos (int node) const;
    };

    /** Panel de Noise Reduction: boton "Obtener perfil de la seleccion" + grafica del perfil. */
    class NoiseProfilePanel : public DialogGraph
    {
    public:
        explicit NoiseProfilePanel (ParamDialog& d);
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        juce::TextButton captureBtn { "Obtener perfil de la seleccion" };
        juce::Label status;
        void updateStatus();
    };
}
