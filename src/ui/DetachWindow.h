#pragma once
#include <JuceHeader.h>
#include "ui/Theme.h"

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

    /** Ventana aparte (redimensionable / maximizable) para ver el Channel Rack, la Playlist o el piano
        roll a tamano completo. Al cerrarla se devuelven los componentes a la vista Crear. */
    class DetachWindow : public juce::DocumentWindow
    {
    public:
        DetachWindow (const juce::String& title, DetachHost* host, std::function<void()> onClosed)
            : DocumentWindow (title, theme::background, DocumentWindow::allButtons), closed (std::move (onClosed))
        {
            setUsingNativeTitleBar (true);
            setContentOwned (host, false);
            setResizable (true, false);
            setResizeLimits (480, 260, 10000, 10000);
            auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr
                            ? juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea
                            : juce::Rectangle<int> (0, 0, 1400, 900);
            setBounds (area.reduced (20));
            setVisible (true);
            toFront (true);
        }
        void closeButtonPressed() override
        {
            auto cb = closed;
            clearContentComponent();   // el host devuelve sus componentes
            if (cb) cb();
        }

    private:
        std::function<void()> closed;
    };
}
