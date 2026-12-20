// XS-12 Turbo - panel copiado de la foto de la maquina original (distribucion, colores, botones, faders,
// LEDs y pantalla), con marca propia. Coordenadas de diseno = pixeles de la foto de referencia (1024 x 853).
#pragma once

#include "plugin/Sp12Processor.h"

class Sp12Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Sp12Editor (Sp12Processor&);
    ~Sp12Editor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool) override;

    static constexpr float kW = 1024.0f, kH = 853.0f;

    class Button;
    class Fader;
    class Knob;
    class Lcd;

private:
    void timerCallback() override;
    void showMessage (const juce::String&);
    juce::String message;
    juce::uint32 messageUntil = 0;
    int midiScanTicks = 0;
    Button& add (Sp12Key k, int style, float cx, float cy, float size);
    void place (juce::Component& c, juce::Rectangle<float> design);
    void drawArt (juce::Graphics&, float s);
    void drawLeds (juce::Graphics&);

    Sp12Processor& proc;
    std::vector<std::unique_ptr<Button>> buttons;
    std::vector<std::unique_ptr<Fader>> faders;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::unique_ptr<Lcd> lcd;
    std::vector<std::pair<juce::Component*, juce::Rectangle<float>>> placed;
    juce::TextButton folderButton { "Carpeta de la SP-12..." };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Image art;
    uint8_t shown8c = 0, shown90 = 0;
    Button* latched = nullptr;
    Button* latchedErase = nullptr;
    juce::Array<Button*> erasePads;
    bool wasRecording = false;
    bool recording() const;
    void releaseErase();
    std::vector<std::pair<int, Sp12Key>> heldKeys;
    friend class Button;
};

// Panel + barra Studio Bridge (lo que devuelve createEditor)
juce::AudioProcessorEditor* makeSp12Editor (Sp12Processor&);
