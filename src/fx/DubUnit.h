#pragma once
#include "fx/NativeInsertBase.h"
#include "fx/LiveInput.h"

/** DUBWISE U-1 "Live Dub Unit": recreacion propia (estilo FX-ONE de Beni Dub) de una unidad de
    efectos de dub en directo. Cuatro generadores (sirena dub, FM square, lickshot, sonar) con
    GAIN, TUNE, RATE, SWEEP y disparadores (A con enclavamiento), FX VOLUME; entrada AUX (la senal
    de la pista) en modo LINE o SPRING (muelle emulado) con VOLUME y ECHO; canal de MICROFONO
    (entrada 1 de la tarjeta) con previo, compresion suave siempre activa, filtro anti-pop, ECHO y
    MUTE; motor de eco de cinta con VOLUME, FEEDBACK, FILTER (paso bajo <- plano -> paso alto),
    DELAY con cambio de tono al mover el tiempo, LOOP (congelar) y CUT; salida mono con VOLUME y
    medidor de LED. */
namespace syntri::fx
{
    class DubUnit : public NativeInsert
    {
    public:
        DubUnit();
        ~DubUnit() override;
        AudioProcessorEditor* createEditor() override;
        /** Disparadores (A-D) y LOOP/CUT del eco: los maneja el panel (no se guardan). */
        std::array<std::atomic<bool>, 4> trigger {};
        std::atomic<bool> latchA { false }, loop { false }, cut { false };
        std::atomic<float> outMeter { 0.0f };
        std::array<std::atomic<float>, 4> genMeter {};
        static constexpr const char* gen[4] = { "a", "b", "c", "d" };

    protected:
        void prepare() override;
        void process (AudioBuffer<float>&) override;

    private:
        struct Gen
        {
            double ph = 0, lfo = 0, pingT = 10.0;
            float env = 0, sweep = 0, pingAmp = 0, pingNext = 0;
            bool wasOn = false;
        };
        std::array<Gen, 4> g;
        std::vector<float> echo, springBuf, micBuf;
        int echoPos = 0, springPos = 0;
        double delaySmooth = 0.3;
        float fbLp = 0, fbHp = 0, fbHpIn = 0, tapeLp = 0, micHp1 = 0, micHp2 = 0, micPrev1 = 0, micPrev2 = 0, micEnv = 0, outPeak = 0;
        std::array<float, 6> apState {};
        std::array<std::vector<float>, 6> apBuf;
        std::array<int, 6> apPos {};
        float springLp = 0;
        std::array<float, 4> tuneK {}, rateK {}, sweepK {};
        float genSample (int i, bool on);
        bool micRegistered = false;
    };

    std::unique_ptr<juce::AudioPluginInstance> makeDubUnit();
    std::vector<InsertPreset> dubUnitPresets (const juce::String& id);
}
