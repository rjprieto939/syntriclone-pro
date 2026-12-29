#pragma once
#include "core/WaveDocument.h"
#include "ui/Theme.h"

namespace syntri
{
    class SpectralRenderer;

    /** Vista de onda (Waveform View): onda verde sobre negro, reglas de tiempo/amplitud,
        seleccion, cursor, marcadores, zoom suave con la rueda y vista espectral. */
    class WaveformView : public juce::Component,
                         private juce::ChangeListener,
                         private juce::Timer,
                         private juce::ScrollBar::Listener
    {
    public:
        enum class DisplayMode { waveform, spectral };

        explicit WaveformView (WaveDocument&);
        ~WaveformView() override;

        std::function<bool()> isPlaying;
        std::function<juce::int64()> getPlayPosition;
        std::function<void (const juce::MouseEvent&)> onContextMenu;
        std::function<void()> onViewChanged;

        // Zoom / navegacion
        void zoomIn();
        void zoomOut();
        void zoomFull();
        void zoomToSelection();
        void zoomVerticalIn();
        void zoomVerticalOut();
        void zoomVerticalReset();
        void scrollToSample (juce::int64 s);
        juce::int64 getViewStart() const noexcept { return (juce::int64) viewStart; }
        juce::int64 getViewEnd() const;

        void setDisplayMode (DisplayMode m);
        DisplayMode getDisplayMode() const noexcept { return mode; }
        SpectralRenderer& getSpectralRenderer() noexcept { return *spectral; }

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void mouseMagnify (const juce::MouseEvent&, float scale) override;

        static juce::String formatTime (double seconds, bool withMillis = true);

    private:
        WaveDocument& doc;
        DisplayMode mode = DisplayMode::waveform;
        juce::ScrollBar hScroll { false };

        double viewStart = 0.0;      // primera muestra visible
        double spp = 100.0;          // muestras por pixel
        double targetSpp = 100.0;    // para el zoom suave
        double zoomAnchorSample = 0.0;
        float zoomAnchorX = 0.0f;
        float vZoom = 1.0f;          // zoom vertical
        bool firstLayout = true;

        // Interaccion
        juce::int64 dragAnchor = 0;
        int draggingMarker = -1;
        bool selecting = false;

        // Cache de picos (min/max por bloques)
        static constexpr int peakBlock = 256;
        std::vector<std::vector<std::pair<float, float>>> peaks;
        juce::uint32 peakVersion = 0;

        std::unique_ptr<SpectralRenderer> spectral;
        juce::int64 lastPlayPos = -1;

        juce::Rectangle<int> rulerArea() const, overviewArea() const;   // vista general de todo el archivo
        void drawOverview (juce::Graphics&);
        void moveOverview (int x);
        bool draggingOverview = false;
        juce::Rectangle<int> waveArea() const;
        juce::Rectangle<int> ampRulerArea() const;
        juce::Rectangle<int> laneArea (int ch) const;

        double xToSample (float x) const;
        float sampleToX (double s) const;
        void clampView();
        void updateScrollBar();
        void rebuildPeaks();
        void setSpp (double newSpp, float anchorX, bool smooth);
        int markerAt (juce::Point<int> p) const;

        void drawRuler (juce::Graphics&);
        void drawAmplitudeRuler (juce::Graphics&);
        void drawLane (juce::Graphics&, int ch);
        void drawSpectral (juce::Graphics&);
        void drawOverlays (juce::Graphics&);

        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void timerCallback() override;
        void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformView)
    };
}
