// XS-01: panel del mini sintetizador con correa de 1982 (distribucion del original, marca propia)
#pragma once

#include <JuceHeader.h>
#include "plugin/Xs01Processor.h"

#include <set>

class Xs01Look final : public juce::LookAndFeel_V4
{
public:
    Xs01Look();
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
};

class Xs01Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Xs01Editor (Xs01Processor&);
    ~Xs01Editor() override;
    static constexpr float kW = 1400.0f, kH = 620.0f;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool) override;
    void focusLost (FocusChangeType) override { releaseComputerKeys(); }

private:
    class Wheel;
    class Keys;
    struct Fader { std::unique_ptr<juce::Slider> s; std::unique_ptr<juce::SliderParameterAttachment> a; juce::Rectangle<float> r; juce::String label; int group; bool rack; };
    struct Switch { std::unique_ptr<juce::ToggleButton> b; std::unique_ptr<juce::ButtonParameterAttachment> a; juce::Rectangle<float> r; juce::String top, bottom, label; int group; bool rack; };

    juce::Slider& addFader (const char* id, juce::Rectangle<float> r, const juce::String& label, int group, bool rack = false);
    void addSwitch (const char* id, juce::Rectangle<float> r, const juce::String& top, const juce::String& bottom, const juce::String& label, int group, bool rack = false);
    void timerCallback() override;
    void updateRack();
    void presetMenu();
    void releaseComputerKeys();
    juce::Rectangle<float> S (juce::Rectangle<float> r) const { return r * ((float) getWidth() / kW); }

    Xs01Processor& proc;
    Xs01Look look;
    juce::TooltipWindow tips { this, 600 };
    std::vector<Fader> faders;
    std::vector<Switch> switches;
    std::unique_ptr<Wheel> bendWheel, modWheel;
    std::unique_ptr<Keys> keys;
    juce::Slider breath;
    juce::TextButton prev { "<" }, next { ">" }, preset, rackButton { "STUDIO RACK" };
    bool rackOpen = false, shownPower = true;
    int shownPreset = -1, octave = 0, snapTicks = 0;
    std::set<int> held;
    juce::String shownState;
    juce::Image body;      // carcasa ya dibujada (solo cambia al cambiar de tamano)
};

juce::AudioProcessorEditor* makeXs01Editor (Xs01Processor&);
