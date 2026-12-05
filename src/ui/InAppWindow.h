#pragma once
#include <JuceHeader.h>
#include "ui/Theme.h"

namespace syntri
{
    /** Ventana INTERNA de la aplicacion: un panel flotante dentro de la ventana principal (no una
        ventana aparte del sistema). Barra de titulo para moverla, doble clic para maximizar dentro de
        la app, boton de cerrar, esquina para cambiar el tamano. Se queda siempre dentro de la app. */
    class InAppWindow : public juce::Component, private juce::ComponentListener
    {
    public:
        static constexpr int titleH = 26, border = 3;

        InAppWindow (const juce::String& title, juce::Component* content, bool owned, juce::Component* centreAround, bool resizable)
            : contentOwned (owned), canResize (resizable)
        {
            setName (title);
            setWantsKeyboardFocus (false);
            all().add (this);
            addAndMakeVisible (closeBtn);
            closeBtn.onClick = [this] { closeButtonPressed(); };
            closeBtn.setTooltip ("Cerrar");
            constrainer.setMinimumSize (220, titleH + 60);
            if (canResize)
            {
                corner = std::make_unique<juce::ResizableCornerComponent> (this, &constrainer);
                addAndMakeVisible (*corner);
            }
            setContent (content);
            addMouseListener (this, true);
            auto* h = host();
            if (h == nullptr && centreAround != nullptr) h = centreAround->getTopLevelComponent();
            if (h != nullptr)
            {
                h->addAndMakeVisible (this);
                juce::Rectangle<int> area = h->getLocalBounds();
                juce::Point<int> c = area.getCentre();
                if (centreAround != nullptr && centreAround != h && h->isParentOf (centreAround))
                    c = h->getLocalPoint (centreAround, centreAround->getLocalBounds().getCentre());
                setSize (juce::jmin (getWidth(), area.getWidth()), juce::jmin (getHeight(), area.getHeight()));
                setCentrePosition (c);
                keepInside();
            }
            else
            {
                // sin ventana principal (pruebas): ventana normal del sistema
                addToDesktop (juce::ComponentPeer::windowHasTitleBar | juce::ComponentPeer::windowHasCloseButton);
                centreWithSize (getWidth(), getHeight());
            }
            setVisible (true);
            toFront (true);
        }

        ~InAppWindow() override
        {
            all().removeFirstMatchingValue (this);
            if (content != nullptr)
            {
                content->removeComponentListener (this);
                if (contentOwned) delete content.getComponent();
                else removeChildComponent (content);
            }
        }

        /** Por defecto se destruye (de forma segura, despues del evento). */
        virtual void closeButtonPressed()
        {
            juce::Component::SafePointer<InAppWindow> sp (this);
            juce::MessageManager::callAsync ([sp] { if (sp != nullptr) delete sp.getComponent(); });
            setVisible (false);
        }

        juce::Component* getContentComponent() const { return content; }
        /** Suelta el contenido sin destruirlo (para devolver componentes prestados). */
        void clearContentComponent()
        {
            if (content == nullptr) return;
            content->removeComponentListener (this);
            if (contentOwned) delete content.getComponent();
            else removeChildComponent (content);
            content = nullptr;
        }
        void setResizeLimits (int minW, int minH) { constrainer.setMinimumSize (minW, minH + titleH); }

        /** Componente principal donde viven las ventanas internas (lo fija la ventana principal). */
        static juce::Component*& hostRef() { static juce::Component* h = nullptr; return h; }
        static juce::Component* host() { return hostRef(); }
        static void setHost (juce::Component* c) { hostRef() = c; }
        static juce::Array<InAppWindow*>& all() { static juce::Array<InAppWindow*> a; return a; }

        /** Cierra la ventana (interna o del sistema) que contiene a 'c'. */
        static void closeWindowContaining (juce::Component* c)
        {
            if (c == nullptr) return;
            if (auto* w = c->findParentComponentOfClass<InAppWindow>())
            {
                w->closeButtonPressed();
                return;
            }
            if (auto* dw = c->findParentComponentOfClass<juce::DocumentWindow>())
            {
                juce::Component::SafePointer<juce::DocumentWindow> sp (dw);
                juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->closeButtonPressed(); });
            }
        }

        void maximise (bool on)
        {
            if (getParentComponent() == nullptr) return;
            if (on && ! maximised) { normalBounds = getBounds(); setBounds (getParentComponent()->getLocalBounds()); }
            else if (! on && maximised) setBounds (normalBounds);
            maximised = on;
        }
        bool isMaximised() const { return maximised; }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds();
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.drawRect (r, 1);
            g.setColour (theme::background);
            g.fillRect (r.reduced (1));
            auto bar = r.reduced (1).removeFromTop (titleH);
            juce::ColourGradient gr (theme::panel.brighter (0.15f), 0.0f, (float) bar.getY(), theme::panel.darker (0.2f), 0.0f, (float) bar.getBottom(), false);
            g.setGradientFill (gr);
            g.fillRect (bar);
            g.setColour (theme::text);
            g.setFont (theme::uiFont (12.5f, true));
            g.drawText (getName(), bar.reduced (10, 0).withTrimmedRight (40), juce::Justification::centredLeft, true);
            g.setColour (theme::wave.withAlpha (0.45f));
            g.drawHorizontalLine (bar.getBottom(), (float) bar.getX(), (float) bar.getRight());
        }
        void resized() override
        {
            closeBtn.setBounds (getWidth() - 30, 3, 26, titleH - 6);
            if (content != nullptr && ! fittingToContent)
            {
                const juce::ScopedValueSetter<bool> svs (settingContentBounds, true);
                content->setBounds (border, titleH + 1, getWidth() - border * 2, getHeight() - titleH - 1 - border);
            }
            if (corner != nullptr) corner->setBounds (getWidth() - 14, getHeight() - 14, 14, 14);
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.originalComponent != this) { toBehindOthersCheck(); return; }   // clic en el contenido: solo al frente
            toFront (true);
            if (e.y < titleH) dragger.startDraggingComponent (this, e);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (e.originalComponent == this && e.mouseDownPosition.y < titleH && ! maximised) { dragger.dragComponent (this, e, nullptr); keepInside(); }
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override { if (e.originalComponent == this && e.y < titleH && canResize) maximise (! maximised); }
        void parentSizeChanged() override { if (maximised) setBounds (getParentComponent()->getLocalBounds()); else keepInside(); }
        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k == juce::KeyPress::escapeKey) { closeButtonPressed(); return true; }
            return false;
        }

    protected:
        void setContent (juce::Component* c)
        {
            content = c;
            if (c == nullptr) return;
            addAndMakeVisible (c);
            setSize (c->getWidth() + border * 2, c->getHeight() + titleH + 1 + border);
            c->addComponentListener (this);
        }

    private:
        void toBehindOthersCheck()
        {
            // trae la ventana al frente sin quitarle el foco del teclado al control pulsado
            if (auto* p = getParentComponent())
                if (p->getIndexOfChildComponent (this) != p->getNumChildComponents() - 1) toFront (false);
        }
        juce::Component::SafePointer<juce::Component> content;
        bool contentOwned = true, canResize = true, maximised = false, settingContentBounds = false, fittingToContent = false;
        juce::Rectangle<int> normalBounds;
        juce::ComponentDragger dragger;
        juce::ComponentBoundsConstrainer constrainer;
        std::unique_ptr<juce::ResizableCornerComponent> corner;
        struct CloseButton : public juce::Button
        {
            CloseButton() : Button ("cerrar") {}
            void paintButton (juce::Graphics& g, bool over, bool down) override
            {
                auto r = getLocalBounds().toFloat().reduced (2.0f);
                g.setColour (down ? juce::Colour (0xffb02020) : over ? juce::Colour (0xffd03030) : juce::Colour (0xff5a2a2a));
                g.fillRoundedRectangle (r, 3.0f);
                g.setColour (juce::Colours::white);
                auto x = r.reduced (r.getWidth() * 0.32f, r.getHeight() * 0.28f);
                g.drawLine (x.getX(), x.getY(), x.getRight(), x.getBottom(), 1.8f);
                g.drawLine (x.getRight(), x.getY(), x.getX(), x.getBottom(), 1.8f);
            }
        } closeBtn;

        void keepInside()
        {
            auto* p = getParentComponent();
            if (p == nullptr) return;
            auto b = getBounds();
            const auto area = p->getLocalBounds();
            if (b.getWidth() > area.getWidth()) b.setWidth (area.getWidth());
            if (b.getHeight() > area.getHeight()) b.setHeight (area.getHeight());
            b.setX (juce::jlimit (area.getX() - b.getWidth() + 80, area.getRight() - 80, b.getX()));
            b.setY (juce::jlimit (area.getY(), area.getBottom() - titleH, b.getY()));
            if (b != getBounds()) setBounds (b);
        }
        void componentMovedOrResized (juce::Component& c, bool, bool wasResized) override
        {
            // el contenido cambio su tamano (p. ej. un editor de plugin): la ventana se ajusta
            if (&c != content.getComponent() || ! wasResized || settingContentBounds) return;
            const juce::ScopedValueSetter<bool> svs (fittingToContent, true);
            setSize (c.getWidth() + border * 2, c.getHeight() + titleH + 1 + border);
            c.setTopLeftPosition (border, titleH + 1);
            if (corner != nullptr) corner->setBounds (getWidth() - 14, getHeight() - 14, 14, 14);
            closeBtn.setBounds (getWidth() - 30, 3, 26, titleH - 6);
            keepInside();
        }
    };

    /** Cuadro de dialogo (pregunta / nombre de preset...) que se abre DENTRO de la aplicacion. */
    class InAppAlert : public juce::AlertWindow
    {
    public:
        InAppAlert (const juce::String& title, const juce::String& message, juce::MessageBoxIconType icon, juce::Component* associated = nullptr)
            : AlertWindow (title, message, icon, associated)
        {
            embed (this);
        }
        /** Mete una ventana de nivel superior (alerta) dentro de la ventana principal. */
        static void embed (juce::Component* w)
        {
            if (auto* h = InAppWindow::host())
            {
                if (w->isOnDesktop()) w->removeFromDesktop();
                h->addChildComponent (w);
            }
        }
    };
}
