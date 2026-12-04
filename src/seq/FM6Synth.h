#pragma once
#include "seq/NativeSynths.h"

/** FM-6: sintetizador FM de 6 operadores con 32 algoritmos al estilo de los FM clasicos de 6
    operadores (tipo DX7 / FM7). Diseno y presets propios: no usa sonidos ni marcas de fabricantes. */
namespace syntri::seq
{
    struct FM6Algorithm
    {
        std::vector<std::pair<int, int>> edges;  // (modulador, destino), operadores 0..5
        std::vector<int> carriers;
        int feedbackOp = 5;
    };
    const FM6Algorithm& fm6Algorithm (int index);

    class FM6Synth : public ParamInstrument
    {
    public:
        static constexpr int numOps = 6, numVoices = 16;
        FM6Synth();
        juce::String getTypeName() const override { return "FM-6"; }
        juce::String getTypeId() const override { return "fm6"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int) override { sr = rate; allNotesOff(); }
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return active.load(); }
        /** Categoria de un preset ("PIANO", "BAJO"...): texto antes de " - ". */
        static juce::String categoryOf (const juce::String& presetName);
        /** Nivel de salida de cada operador de la ultima voz que sono (para el medidor del editor). */
        std::array<std::atomic<float>, numOps> opMeter {};

    private:
        struct Env { int stage = 0; float v = 0; };
        struct Voice
        {
            bool on = false, held = false;
            int note = 0;
            float vel = 0;
            double freq = 440, target = 440;
            double ph[numOps] {};
            float out[numOps] {}, fb1 = 0, fb2 = 0;
            Env env[numOps];
            juce::uint64 age = 0;
        };
        std::array<Voice, numVoices> voices;
        double sr = 44100.0, lfoPh = 0;
        juce::uint64 counter = 0;
        std::atomic<int> active { 0 };
    };
}
