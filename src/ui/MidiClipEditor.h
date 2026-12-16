#pragma once
#include "core/Session.h"
#include "ui/Theme.h"

namespace syntri
{
    /** Piano roll de un clip MIDI de la multipista: dibujar, mover, alargar y borrar notas,
        velocidad por nota, rejilla de la sesion, cuantizar con Timing Correct y exportar .mid. */
    class MidiClipEditor : public juce::Component, private juce::ChangeListener, private juce::Timer, private juce::ScrollBar::Listener
    {
    public:
        MidiClipEditor (Session&, int clipId);
        ~MidiClipEditor() override;

        std::function<void (int note, int velocity)> previewNote;   // velocidad 0 = soltar
        std::function<seq::TimingCorrect()> getTimingCorrect;
        std::function<bool()> isPlaying;
        std::function<juce::int64()> getPlayPosition;   // muestras de la sesion

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        bool keyPressed (const juce::KeyPress&) override;

        /** Para las pruebas: agrega una nota en tiempo de sesion (s). */
        void addNoteAt (double sessionSec, int note, double lengthSec, int velocity);

    private:
        Session& session;
        const int clipId;
        juce::ComboBox gridBox;
        juce::TextButton quantBtn { "Cuantizar" }, zoomInBtn { "+" }, zoomOutBtn { "-" }, exportBtn { "Exportar .mid..." },
                         selAllBtn { "Todo" }, delBtn { "Borrar" }, legatoBtn { "Legato" };
        juce::Slider bpm { juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft };
        juce::Label bpmLabel { {}, "Tempo" }, info;
        juce::ScrollBar hScroll { false }, vScroll { true };
        std::unique_ptr<juce::FileChooser> chooser;

        double pxPerBeat = 90.0, viewBeat = 0.0;
        int noteH = 13, topNote = 84;
        int lastVelocity = 100;
        double lastLengthBeats = 0.25;
        std::vector<int> selected;   // indices en clip.notes

        enum class Drag { none, move, resize, velocity, box };
        Drag drag = Drag::none;
        std::vector<MidiNote> dragStartNotes;
        double dragBeat0 = 0.0;
        int dragNote0 = 0, auditionNote = -1;
        juce::Point<int> boxStart, boxEnd;

        static constexpr int toolbarH = 32, keysW = 58, velH = 78, scrollSize = 14, rulerH = 18;

        const Clip* clip() const;
        double secPerBeat() const { return 60.0 / juce::jmax (20.0, session.getState().bpm); }
        double gridBeats() const;
        double snapBeat (double b) const;
        juce::Rectangle<int> gridArea() const;
        juce::Rectangle<int> velArea() const;
        juce::Rectangle<int> rulerArea() const;
        float beatToX (double b) const;
        double xToBeat (float x) const;
        int yToNote (int y) const;
        int noteToY (int note) const;
        double noteBeat (const Clip&, const MidiNote&) const;   // inicio en negras de la sesion
        juce::Rectangle<float> noteRect (const Clip&, const MidiNote&) const;
        int noteAt (juce::Point<int>, bool* nearRightEdge = nullptr) const;
        void apply (const juce::String& action, const std::function<void (Clip&, MidiClipData&)>& fn, bool live = false);
        void updateScroll();
        void quantizeSelection();
        void deleteSelection();
        void legato();
        void exportMidi();
        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void timerCallback() override;
        void scrollBarMoved (juce::ScrollBar*, double) override;
        juce::int64 lastPlay = -1;
    };
}
