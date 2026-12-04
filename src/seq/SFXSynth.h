#pragma once
#include "seq/NativeSynths.h"

/** SFX Box: instrumento de efectos de sonido sintetizados en tiempo real (nada grabado): disparos,
    laseres, resortes, sonidos de videojuego, golpes, transiciones de edicion, risas y voces
    sinteticas (formantes) y scratches. Cada tecla dispara un efecto distinto (modo kit) o un solo
    efecto se toca cromaticamente (modo melodico). Todo es sintesis propia. */
namespace syntri::seq
{
    struct SfxRecipe
    {
        juce::String name, category;
        int wave = 0;                 // 0 seno, 1 cuadrada, 2 sierra, 3 triangulo, 4 ruido, 5 voz (pulso glotal)
        float f0 = 440, f1 = 440;     // tono inicial y final (Hz)
        float pitchTime = 0.2f;       // tiempo del barrido de tono (s)
        float pitchCurve = 1.0f;      // >1 cae rapido al principio
        float vibRate = 0, vibDepth = 0;            // vibrato (Hz, semitonos)
        std::array<float, 4> arp { 0, 0, 0, 0 };    // pasos de arpegio (semitonos)
        int arpSteps = 0; float arpTime = 0.06f;
        float noise = 0;              // mezcla de ruido
        float fmRatio = 0, fmIndex = 0, fmDecay = 0;
        int filter = 0;               // 0 sin filtro, 1 paso bajo, 2 paso banda, 3 paso alto
        float cut0 = 8000, cut1 = 8000, q = 0.7f;
        int vowel0 = -1, vowel1 = -1; // formantes (0 a, 1 e, 2 i, 3 o, 4 u); -1 = sin formantes
        float attack = 0.002f, length = 0.5f, curve = 2.0f;   // envolvente de volumen
        float gateRate = 0; int gateCount = 0; float gateDuty = 0.6f; bool retrig = false;
        float pulseDrop = 0;          // cada pulso baja tantos semitonos (risas)
        float breath = 0;             // "h" al inicio de cada pulso
        float crushHz = 0; int bits = 0;
        float scratchRate = 0, scratchDepth = 0;    // movimiento de disco (scratch)
        float thump = 0, thumpHz = 60; // golpe grave aniadido
        float sub = 0;                // octava inferior
        float gain = 1.0f;
    };

    const std::vector<SfxRecipe>& sfxRecipes();

    class SFXSynth : public ParamInstrument
    {
    public:
        static constexpr int baseNote = 36;
        static constexpr int numVoices = 16;
        SFXSynth();
        juce::String getTypeName() const override { return "SFX Box"; }
        juce::String getTypeId() const override { return "sfx"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int) override;
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return active.load(); }
        /** Efecto que suena en una nota (modo kit) o el elegido (modo melodico). */
        int recipeForNote (int note) const;

    private:
        struct Svf { float a = 0, b = 0; float process (float x, float g, float k, int mode); };
        struct Voice
        {
            bool on = false;
            int note = 0, recipe = 0;
            float vel = 1, semis = 0;
            double t = 0, ph = 0, fmPh = 0, thumpPh = 0, subPh = 0, scratchPos = 0;
            float held = 0, crushCount = 0, lastPulse = -1;
            Svf filt, form[3];
            juce::uint64 age = 0;
            juce::Random rng;
        };
        std::array<Voice, numVoices> voices;
        double sr = 44100.0;
        std::vector<float> echoBuf;
        int echoPos = 0, tail = 0;
        float lofiHeld = 0, lofiCount = 0;
        juce::uint64 counter = 0;
        std::atomic<int> active { 0 };
        float renderVoice (Voice&, const SfxRecipe&, float timeScale, float bright);
    };
}
