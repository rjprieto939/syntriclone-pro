// XS-50: panel (sintetizador lineal de 1987 con marca propia): pantalla de 2 x 40, palanca de balance,
// botones de banco y numero, edicion por paginas como el original, deslizadores y teclado de 61 teclas.
#pragma once

#include <JuceHeader.h>
#include "plugin/Xs50Processor.h"

#include <map>
#include <set>

class Xs50Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Xs50Editor (Xs50Processor&);
    ~Xs50Editor() override;

    static constexpr float kW = 1600.0f, kH = 720.0f;

    void paint (juce::Graphics&) override;
    void resized() override {}
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;

    Xs50Processor& proc;

    // edicion
    enum Target { tUP1 = 0, tUP2, tUCOM, tLP1, tLP2, tLCOM, tPATCH };
    bool editing = false;
    int target = tUP1;
    int page[3] = { 0, 0, 0 };      // pagina por tipo (parcial, comun, patch)
    int cursor = 0;
    void showMessage (const juce::String& s, int ms = 2500) { message = s; messageUntil = juce::Time::getMillisecondCounter() + (juce::uint32) ms; repaint(); }

    // lo usa tambien el panel con foto
    void press (int id);
    void typeDigit (int d);
    juce::String lcdLine (int line) const;
    void setValue01 (float v01);
    void toneBalance (float x, float y);
    int bankWaiting() const { return pendingBank; }

private:
    struct Btn { juce::Rectangle<float> r; juce::String label, sub; int id; };
    std::vector<Btn> buttons;
    void buildButtons();
    void timerCallback() override;

    juce::Rectangle<float> S (juce::Rectangle<float> r) const;
    float sc() const { return (float) getWidth() / kW; }

    // dibujo
    void drawBody (juce::Graphics&);
    void drawLcd (juce::Graphics&);
    void drawButton (juce::Graphics&, const Btn&);
    void drawKeyboard (juce::Graphics&);
    void drawStick (juce::Graphics&);
    void drawSliders (juce::Graphics&);
    void drawChart (juce::Graphics&);

    // paginas
    struct Param { const char* label; int offset; };
    struct Page { const char* title; std::vector<Param> params; };
    const std::vector<Page>& pagesFor (int t) const;
    int kindOf (int t) const { return t == tPATCH ? 2 : (t == tUCOM || t == tLCOM) ? 1 : 0; }
    int blockOf (int t) const;
    void changeValue (int delta);
    int typed = -1;
    juce::uint32 typedAt = 0;

    // teclado
    int keyAt (juce::Point<float> p, int& velocity) const;
    int mouseKey = -1;
    std::set<int> computerKeys;
    int octave = 0;
    // controles que se arrastran
    enum Drag { dNone, dStick, dBender, dVolume, dBalance, dValue, dLcd };
    Drag drag = dNone;
    juce::Point<float> stickPos { 0.5f, 0.5f };
    float benderPos = 0.5f;
    float lcdDragAccum = 0.0f;
    int pendingBank = -1;
    juce::uint32 bankBlink = 0;
    juce::String message;
    juce::uint32 messageUntil = 0;
    int shownPatch = -1;
    juce::Image chartCache;
};

juce::AudioProcessorEditor* makeXs50Editor (Xs50Processor&);
