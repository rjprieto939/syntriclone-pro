#pragma once
#include <JuceHeader.h>
#include "ui/Theme.h"

namespace syntri
{
    /** Ventana de herramienta NO modal (racks, editores de sintes, chop...): deja usar el resto del
        programa y las ventanas de los plugins mientras esta abierta. Se destruye al cerrarla. */
    class ToolWindow : public juce::DocumentWindow
    {
    public:
        ToolWindow (const juce::String& title, juce::Component* content, juce::Component* centreAround, bool resizable = true)
            : DocumentWindow (title, theme::background, DocumentWindow::closeButton | DocumentWindow::minimiseButton)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (content, true);
            setResizable (resizable, false);
            if (centreAround != nullptr)
                centreAroundComponent (centreAround, getWidth(), getHeight());
            else
                centreWithSize (getWidth(), getHeight());
            setVisible (true);
            toFront (true);
        }
        void closeButtonPressed() override { delete this; }

        /** Cierra todas las ventanas de herramientas (p. ej. al cambiar de proyecto, porque los racks se destruyen). */
        static void closeAll()
        {
            for (int i = juce::Desktop::getInstance().getNumComponents(); --i >= 0;)
                if (auto* w = dynamic_cast<ToolWindow*> (juce::Desktop::getInstance().getComponent (i)))
                    delete w;
        }

        static ToolWindow* show (const juce::String& title, juce::Component* content, juce::Component* centreAround, bool resizable = true)
        {
            return new ToolWindow (title, content, centreAround, resizable);
        }
    };
}
