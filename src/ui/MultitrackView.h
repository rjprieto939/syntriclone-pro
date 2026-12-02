#pragma once
#include "ui/Theme.h"

namespace syntri
{
    /** Vista multipista (Hito 1: lienzo base con pistas vacias). */
    class MultitrackView : public juce::Component
    {
    public:
        MultitrackView() = default;
        void paint (juce::Graphics& g) override
        {
            g.fillAll (theme::background);
            const int headerW = 180, trackH = 72, rulerH = 22;
            g.setColour (theme::panel);
            g.fillRect (0, 0, getWidth(), rulerH);
            for (int i = 0; i < 8; ++i)
            {
                juce::Rectangle<int> hdr (0, rulerH + i * trackH, headerW, trackH);
                g.setColour (theme::panel);
                g.fillRect (hdr);
                theme::drawBevel (g, hdr, false);
                g.setColour (theme::text);
                g.setFont (theme::uiFont (13.0f, true));
                g.drawText ("Pista " + juce::String (i + 1), hdr.reduced (8, 4), juce::Justification::topLeft);
                juce::Rectangle<int> lane (headerW, rulerH + i * trackH, getWidth() - headerW, trackH);
                g.setColour (theme::waveBg);
                g.fillRect (lane);
                g.setColour (theme::grid);
                g.drawHorizontalLine (lane.getBottom() - 1, (float) lane.getX(), (float) lane.getRight());
            }
        }
    };
}
