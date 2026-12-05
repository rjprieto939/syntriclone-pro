#pragma once
#include <JuceHeader.h>
#include "ui/Theme.h"
#include "ui/InAppWindow.h"

namespace syntri
{
    /** Contenedor que coloca unos componentes prestados (no los posee) con una funcion de distribucion. */
    class DetachHost : public juce::Component
    {
    public:
        DetachHost (std::vector<juce::Component*> parts, std::function<void (juce::Rectangle<int>)> layoutFn)
            : children (std::move (parts)), layout (std::move (layoutFn))
        {
            for (auto* c : children) addAndMakeVisible (c);
        }
        ~DetachHost() override
        {
            for (auto* c : children)
                if (c->getParentComponent() == this) removeChildComponent (c);
        }
        void resized() override { if (layout) layout (getLocalBounds()); }
        void paint (juce::Graphics& g) override { g.fillAll (theme::background); }
        const std::vector<juce::Component*>& parts() const { return children; }

    private:
        std::vector<juce::Component*> children;
        std::function<void (juce::Rectangle<int>)> layout;
    };

    /** Panel a tamano completo (Channel Rack, Playlist o piano roll) DENTRO de la aplicacion:
        ventana interna maximizada que se puede mover o reducir. Al cerrarla se devuelven los
        componentes a la vista Crear. */
    class DetachWindow : public InAppWindow
    {
    public:
        DetachWindow (const juce::String& title, DetachHost* host, std::function<void()> onClosed)
            : InAppWindow (title, host, true, nullptr, true), closed (std::move (onClosed))
        {
            setResizeLimits (480, 260);
            maximise (true);
        }
        void closeButtonPressed() override
        {
            auto cb = closed;
            setVisible (false);
            if (cb) cb();   // el dueno destruye esta ventana (y el host devuelve sus componentes)
        }

    private:
        std::function<void()> closed;
    };
}
