#pragma once
#include "ui/Theme.h"

namespace syntri
{
    /** Look & Feel de la aplicacion: controles redondeados con los colores del tema (theme::skins). */
    class ClassicLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        ClassicLookAndFeel();
        /** Vuelve a poner los colores del tema elegido (theme::setSkin) en todos los controles. */
        void applyTheme();
        int getSliderThumbRadius (juce::Slider&) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
        void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;

        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                                   bool highlighted, bool down) override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

        void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float sliderPos, float minPos,
                               float maxPos, juce::Slider::SliderStyle, juce::Slider&) override;
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start,
                               float end, juce::Slider&) override;

        void drawMenuBarBackground (juce::Graphics&, int w, int h, bool isMouseOverBar, juce::MenuBarComponent&) override;
        juce::Font getMenuBarFont (juce::MenuBarComponent&, int itemIndex, const juce::String& itemText) override;
        juce::Font getPopupMenuFont() override;

        void drawGroupComponentOutline (juce::Graphics&, int w, int h, const juce::String& text,
                                        const juce::Justification&, juce::GroupComponent&) override;

        void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool isVertical,
                            int thumbStart, int thumbSize, bool isMouseOver, bool isMouseDown) override;

        void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
        void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;

        void drawComboBox (juce::Graphics&, int w, int h, bool isDown, int bx, int by, int bw, int bh, juce::ComboBox&) override;

        juce::Font getLabelFont (juce::Label&) override;

        /** Las alertas (avisos, confirmaciones) se abren DENTRO de la aplicacion. */
        juce::AlertWindow* createAlertWindow (const juce::String& title, const juce::String& message, const juce::String& b1, const juce::String& b2,
                                              const juce::String& b3, juce::MessageBoxIconType icon, int numButtons, juce::Component* assoc) override;
    };
}
