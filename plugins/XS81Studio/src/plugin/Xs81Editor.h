// XS-81 - panel copiado de la foto de la maquina original (laterales de nogal, panel negro con lineas azules,
// faders, teclas, pantalla roja de 16 caracteres), con marca propia. Coordenadas = pixeles de la foto (1280 x 818).
#pragma once

#include "plugin/Xs81Processor.h"

class Xs81Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Xs81Editor (Xs81Processor&);
    ~Xs81Editor() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool) override;

    static constexpr float kW = 1280.0f, kH = 818.0f;
    class Key;
    class Fader;
    class Display;
    class Knob;

private:
    void timerCallback() override;
    Key& add (Xs81Key k, int style, juce::Rectangle<float> r, const juce::String& text = {});
    void place (juce::Component& c, juce::Rectangle<float> design);
    void drawArt (juce::Graphics&, float s);
    void showMessage (const juce::String&);
    void cardMenu (int fader);

    Xs81Processor& proc;
    std::vector<std::unique_ptr<Key>> keys;
    std::vector<std::unique_ptr<Fader>> faders;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::unique_ptr<Display> display;
    std::vector<std::pair<juce::Component*, juce::Rectangle<float>>> placed;
    juce::TextButton folderButton { "Carpeta del XS-81..." };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Image art;
    Key* latched = nullptr;
    Key* latchedErase = nullptr;
    juce::Array<Key*> erased;
    bool wasRecording = false;
    bool recording() const;
    void releaseErase();
    std::vector<std::pair<int, Xs81Key>> heldKeys;
    juce::String message;
    juce::uint32 messageUntil = 0;
    int midiScanTicks = 59, knobTicks = 0;
    friend class Key;
    friend class Fader;
};

// Panel + barra Studio Bridge (lo que devuelve createEditor)
juce::AudioProcessorEditor* makeXs81Editor (Xs81Processor&);
