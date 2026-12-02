#pragma once
#include "core/WaveDocument.h"
#include "ui/ParamDialog.h"

namespace syntri
{
    /** Devuelve false si el usuario cancelo. */
    using ProgressFn = std::function<bool (double)>;
    using ProcessFn = std::function<void (juce::AudioBuffer<float>&, double sampleRate, const ParamValues&, const ProgressFn&)>;

    /** Definicion de un efecto/proceso con su dialogo. */
    struct EffectDef
    {
        juce::String name;
        std::vector<ParamSpec> params;
        ProcessFn process;
        /** Componente extra (grafica interactiva). Recibe el dialogo para leer/escribir parametros. */
        std::function<std::unique_ptr<juce::Component> (ParamDialog&)> makeExtra;
        int extraHeight = 0;
        bool extraLeft = false;
        bool preview = true;
        /** Cola extra (en segundos) que el efecto anade al final (reverb, eco...). */
        std::function<double (const ParamValues&)> tailSeconds;
        /** Comprobacion previa: devuelve un mensaje de error o vacio. */
        std::function<juce::String()> validate;
        /** Preajustes de fabrica (estilo Cool Edit). */
        std::vector<Preset> presets;
        /** Si existe, es un generador: crea audio nuevo que se inserta en el cursor / reemplaza la seleccion. */
        std::function<juce::AudioBuffer<float> (double sampleRate, int channels, const ParamValues&)> generate;
    };

    /** Fuente de reproduccion para la Vista previa (buffer en memoria, en bucle). */
    class BufferSource : public PlaybackSource
    {
    public:
        void set (juce::AudioBuffer<float>&& b, double sr)
        {
            const juce::ScopedLock sl (lock);
            buffer = std::move (b);
            rate = sr;
        }
        double getSourceSampleRate() const override { return rate; }
        juce::int64 getSourceLength() const override { return buffer.getNumSamples(); }
        void renderBlock (juce::AudioBuffer<float>& dest, int numSamples, juce::int64 start) override
        {
            const juce::ScopedTryLock sl (lock);
            dest.clear (0, numSamples);
            if (! sl.isLocked() || buffer.getNumChannels() == 0)
                return;
            const int len = buffer.getNumSamples();
            for (int ch = 0; ch < dest.getNumChannels(); ++ch)
            {
                const float* s = buffer.getReadPointer (juce::jmin (ch, buffer.getNumChannels() - 1));
                float* d = dest.getWritePointer (ch);
                for (int i = 0; i < numSamples; ++i)
                {
                    const auto p = start + i;
                    if (p >= 0 && p < len)
                        d[i] = s[p];
                }
            }
        }

    private:
        juce::AudioBuffer<float> buffer;
        double rate = 44100.0;
        juce::CriticalSection lock;
    };

    /** Ejecuta un proceso pesado en segundo plano con ventana de progreso y boton Cancelar. */
    class BackgroundTask : public juce::ThreadWithProgressWindow
    {
    public:
        using Work = std::function<void (juce::AudioBuffer<float>&, const ProgressFn&)>;
        using Done = std::function<void (juce::AudioBuffer<float>&)>;

        static void run (const juce::String& title, juce::AudioBuffer<float>&& data, Work work, Done done,
                         juce::Component* centreAround)
        {
            // Bloques pequenos: proceso directo, sin ventana
            if ((juce::int64) data.getNumSamples() * data.getNumChannels() < 1500000)
            {
                work (data, [] (double) { return true; });
                done (data);
                return;
            }
            auto* t = new BackgroundTask (title, std::move (data), std::move (work), std::move (done), centreAround);
            t->launchThread();
        }

        void run() override
        {
            work (data, [this] (double p) {
                setProgress (juce::jlimit (0.0, 1.0, p));
                return ! threadShouldExit();
            });
        }

        void threadComplete (bool userPressedCancel) override
        {
            if (! userPressedCancel && ! threadShouldExit())
                done (data);
            delete this;
        }

    private:
        BackgroundTask (const juce::String& title, juce::AudioBuffer<float>&& d, Work w, Done dn, juce::Component* c)
            : ThreadWithProgressWindow (title, true, true, 10000, "Cancelar", c),
              data (std::move (d)), work (std::move (w)), done (std::move (dn))
        {
            setStatusMessage ("Procesando " + juce::String ((double) data.getNumSamples() / 44100.0, 1) + " s de audio...");
        }

        juce::AudioBuffer<float> data;
        Work work;
        Done done;
    };

    /** Remuestreo de alta calidad (Lagrange de 4 puntos, con filtro anti-alias al reducir). */
    juce::AudioBuffer<float> resampleBuffer (const juce::AudioBuffer<float>& in, double fromRate, double toRate);
}
