#pragma once
// Panel frontal del teclado muestreador (diseno propio inspirado en la distribucion del original):
// chasis texturizado, pantalla fluorescente de 22 caracteres con indicadores, botones de goma con LED, deslizadores de volumen y
// Data Entry, ruedas de pitch y modulacion, teclado de 61 notas con velocidad y presion polifonica.
#include <JuceHeader.h>
#include "gui/Asr10Host.h"

namespace asr10
{
    class Asr10Panel : public juce::Component, private juce::Timer
    {
    public:
        explicit Asr10Panel (Asr10Host&);
        ~Asr10Panel() override;

        static constexpr int designW = 1600, designH = 560;
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;

        /** Teclas que se tocan desde fuera (MIDI del host o del controlador). */
        void noteFromMidi (int note, int velocity);
        std::function<void (int note, int velocity)> onLocalNote;   // para el monitor/MIDI out

        struct PanelButton
        {
            juce::String label, label2, group;   // rotulo principal y secundario (p. ej. "1" y "ENV 1")
            int code = -1;          // codigo del KPC (se envia 0x80|code al pulsar)
            int light = -1;         // luz roja del KPC (-1 = sin LED)
            int light2 = -1;        // luz amarilla (pistas: instrumento seleccionado)
            juce::Rectangle<float> r;
            bool down = false;
        };
        const std::vector<PanelButton>& getButtons() const { return buttons; }
        // para el panel con foto: 0 volumen, 1 DATA ENTRY, 2 pitch, 3 modulacion
        void setControl (int i, float v) { (i == 0 ? volume : i == 1 ? data : i == 2 ? pitch : mod) = v; sendAnalog(); }
        float control (int i) const { return i == 0 ? volume : i == 1 ? data : i == 2 ? pitch : mod; }
        void paintVfd (juce::Graphics&, juce::Rectangle<float> where);
        bool blinking() const { return blinkOn; }

    private:
        Asr10Host& host;
        std::vector<PanelButton> buttons;
        juce::Image chassis;      // textura del chasis (se dibuja una vez)
        juce::Rectangle<float> vfdArea, volumeArea, dataArea, pitchWheel, modWheel, keysArea, driveArea, logoArea, meterArea;
        float volume = 0.98f, data = 0.7f, pitch = 0.5f, mod = 0.0f;
        void sendAnalog();
        int dragTarget = -1;      // 0 vol, 1 data, 2 pitch, 3 mod, 10+ tecla, 100+ boton
        int heldKey = -1, hoverButton = -1;
        static constexpr int powerCode = 0x100;   // no es un boton del enlace KPC
        static constexpr int patchCode = 0x110, audioCode = 0x120;   // pines del 68302
        bool lastPower = false;
        int lastAudioLeds = 0;
        int recLatch = -1;                 // RECORD retenido para poder pulsar PLAY con el raton
        juce::uint32 recLatchUntil = 0;
        void releaseRecLatch();
        std::array<int, 128> keyVel {};
        std::array<bool, 128> extKeys {};
        uint32_t lastMidiKeysVersion = 0;   // teclas del controlador MIDI marcadas en pantalla
        uint32_t lastChanges = 0;
        bool lastBusy = false;
        float transform = 1.0f;
        juce::Point<float> offset;

        void buildLayout();
        void renderChassis();
        juce::Point<float> toDesign (juce::Point<float>) const;
        int keyAt (juce::Point<float>, float* velocity) const;
        juce::Rectangle<float> keyRect (int note, bool& black) const;
        void drawVfd (juce::Graphics&);
        void drawButton (juce::Graphics&, const PanelButton&, uint8_t lightState);
        void drawSlider (juce::Graphics&, juce::Rectangle<float>, float value, const juce::String& label);
        void drawWheel (juce::Graphics&, juce::Rectangle<float>, float value, bool spring, const juce::String& label);
        void drawKeyboard (juce::Graphics&);
        void drawDrive (juce::Graphics&);
        void timerCallback() override;
        bool blinkOn = true;
        int blinkCount = 0;
    };
}
