// KINGSTON 90s WORKSTATION: panel (madera, metal, LCD turquesa, pads, mezclador)
#pragma once
#include "plugin/KingstonProcessor.h"
#include <set>

class KingstonEditor final : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    static constexpr float kW = 1316, kH = 694;
    explicit KingstonEditor (KingstonProcessor&);
    ~KingstonEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int, int) override;

    // lo usan los mandos
    KingstonProcessor& proc;
    void touched (const juce::String& label, const juce::String& value);   // aviso en la linea baja del LCD
    juce::String hint; juce::uint32 hintUntil = 0;
    void showBrowser (int category);
    void setView (int);                       // 0 teclado, 1 pasos, 2 piano roll, 3 pistas
    int view = 0, octave = 0, bar = 0, page = 0, op = 0;
    void setPage (int);                       // abre la pantalla ampliada
    void openMachine (int); void closeMachine(); int machineOpen = -1;   // panel de una maquina en vivo encima del de la Kingston
    void openLcd(); void closeLcd(); bool browserIs (int) const;
    std::function<void (juce::String)> say = [] (juce::String) {};
    void loadDialog();
    void exportMenu (juce::Component& target);

private:
    class Lcd; class Glass; class Pads; class Keys; class Grid; class Tracks; class Mixer; class Browser; class Content;
    void timerCallback() override;
    template <typename T, typename... A> T* add (juce::Rectangle<float> r, A&&... a);
    void build();
    juce::Image chassis;
    std::unique_ptr<Content> content;
    juce::OwnedArray<juce::Component> controls;
    Glass* glass = nullptr; juce::Component* shut = nullptr; bool lcdOpen = false;
    Lcd* lcd = nullptr; Pads* pads = nullptr; Keys* keys = nullptr; Grid* grid = nullptr; Tracks* tracks = nullptr; Mixer* mixer = nullptr; juce::Component* vu = nullptr;
    class Room; std::unique_ptr<Room> room;
    std::unique_ptr<Browser> browser;
    std::set<int> heldKeys;
    int shownRev = -1; bool blink = false; int frame = 0; juce::uint32 lastState = 0;
   #if ! defined (KINGSTON_EMBEDDED)      // XStudio ya tiene la suya
    juce::TooltipWindow tips { this, 600 };
   #endif
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KingstonEditor)
};

juce::AudioProcessorEditor* makeKingstonEditor (KingstonProcessor&);
