#pragma once
#include <JuceHeader.h>
#include "ui/InAppWindow.h"

namespace syntri
{
    /** Ventana de herramienta NO modal (racks, editores de sintes, chop...): ahora es una ventana
        INTERNA de la aplicacion (panel flotante dentro de la ventana principal). Se destruye al cerrarla. */
    class ToolWindow : public InAppWindow
    {
    public:
        ToolWindow (const juce::String& title, juce::Component* content, juce::Component* centreAround, bool resizable = true)
            : InAppWindow (title, content, true, centreAround, resizable) {}

        /** Cierra todas las ventanas de herramientas (p. ej. al cambiar de proyecto, porque los racks se destruyen). */
        static void closeAll()
        {
            auto list = all();
            for (auto* w : list)
                if (auto* tw = dynamic_cast<ToolWindow*> (w))
                    delete tw;
        }

        /** Ventanas de herramientas abiertas ahora. */
        static juce::Array<ToolWindow*> openWindows()
        {
            juce::Array<ToolWindow*> r;
            for (auto* w : all())
                if (auto* tw = dynamic_cast<ToolWindow*> (w)) r.add (tw);
            return r;
        }

        static ToolWindow* show (const juce::String& title, juce::Component* content, juce::Component* centreAround, bool resizable = true)
        {
            return new ToolWindow (title, content, centreAround, resizable);
        }
    };
}
