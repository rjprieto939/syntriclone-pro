#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** Playlist (modo cancion, estilo FL Studio): bloques de patrones en pistas, arreglos por canal,
        rejilla con cuantizacion y carriles de automatizacion de la cancion. */
    class PlaylistView : public juce::Component, public juce::FileDragAndDropTarget, public juce::DragAndDropTarget, private juce::Timer
    {
    public:
        PlaylistView (seq::SequencerEngine&, CreateView&);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void syncSongButton();
        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void filesDropped (const juce::StringArray& f, int, int) override { for (auto& x : f) addAudioPattern (juce::File (x)); }
        bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("sample:"); }
        void itemDropped (const SourceDetails& d) override { addAudioPattern (juce::File (d.description.toString().substring (7))); }

        /** Rejilla en ticks (384 = compas). */
        int snapTicks() const;
        /** Divide un bloque en un bloque por canal (y por pad si splitPads) en pistas libres. Devuelve los bloques creados. */
        static int splitClipByChannels (seq::SequencerEngine&, int clipId, bool splitPads);
        /** Cuantiza inicio y duracion de todos los bloques (y puntos de automatizacion) a la rejilla. */
        static void quantizeSong (seq::Song&, int grid);

        juce::Button& playSongButton() { return playSongBtn; }
        juce::Button& recSongButton() { return recSongBtn; }
    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        std::unique_ptr<juce::FileChooser> chooser;
        juce::ComboBox snapBox;
        /** Lista de la izquierda: patrones, audio (canales con una muestra) o automatizacion. */
        juce::TextButton pickTabs[3] { juce::TextButton ("Patrones"), juce::TextButton ("Audio"), juce::TextButton ("Autom.") };
        juce::TextButton toolBtns[5];   // lapiz, brocha, goma, corte, lupa
        int pickTab = 0, tool = 0, pickScroll = 0, pickChannel = -1, volTrack = -1;
        struct PickItem { int sequence, channel; juce::String name; juce::Colour colour; };
        std::vector<PickItem> pickItems() const;
        juce::Rectangle<int> pickRect (int i) const { return { 6, toolH + 32 + i * 44 - pickScroll, pickW() - 13, 40 }; }
        void pickMenu (const PickItem&);
        void drawPicker (juce::Graphics&);
        void drawNotes (juce::Graphics&, juce::Rectangle<int>, const seq::Sequence&, int channel, int note, juce::Colour) const;
        void drawTool (juce::Graphics&, juce::Rectangle<float>, int, juce::Colour) const;
        void applyTool (const juce::MouseEvent&, bool dragging);
        void paintClip (int track, int start);
        void addAudioPattern (const juce::File&);
        void paintOverChildren (juce::Graphics&) override;
        juce::Colour clipColour (int sequence, int channel) const;
        int pickW() const { return getWidth() >= 820 ? 152 : 0; }
        int gx() const { return pickW() + headerW; }
        juce::Rectangle<int> trackHeader (int t) const { return { pickW(), tracksTop() + (t - scrollTrack) * trackH, headerW - 1, trackH - 1 }; }
        juce::Rectangle<int> ledR (juce::Rectangle<int> h) const { return trackH >= 40 ? juce::Rectangle<int> (h.getX() + 5, h.getBottom() - 21, 16, 16) : juce::Rectangle<int> (h.getX() + 3, h.getY() + 4, 14, 16); }
        juce::Rectangle<int> msR (juce::Rectangle<int> h, int i) const { return trackH >= 40 ? juce::Rectangle<int> (h.getX() + 24 + i * 21, h.getBottom() - 21, 18, 17) : juce::Rectangle<int> (h.getX() + 66 + i * 19, h.getY() + 4, 17, 17); }
        juce::Rectangle<int> volR (juce::Rectangle<int> h) const { return trackH >= 40 ? juce::Rectangle<int> (h.getX() + 93, h.getBottom() - 21, h.getWidth() - 103, 17) : juce::Rectangle<int> (h.getX() + 126, h.getY() + 4, h.getWidth() - 131, 17); }
        juce::TextButton songBtn { "MODO CANCION" }, playSongBtn { "PLAY CANCION" }, stopSongBtn { "STOP" }, recSongBtn { "REC" }, quantBtn { "Cuantizar" }, autoBtn { "+ Automatizacion" },
                         splitBtn { "Dividir por canales" }, exportBtn { "Canales -> Multipista" },
                         grooveBtn { "Groove" }, structBtn { "Estructura" };
        static constexpr int sectionH = 18;
        int sectionsH() const { const auto& s = engine.getSong(); return s.showSections && ! s.sections.empty() ? sectionH : 0; }
        void showStructureMenu();
        void showSectionMenu (int section, int bar);

        double barW = 48.0;              // pixeles por compas
        int trackH = 46, scrollTick = 0, scrollTrack = 0, selectedId = -1;
        static constexpr int headerW = 150, toolH = 34, rulerH = 20, laneH = 54;

        // arrastre
        enum class Drag { none, move, resize, autoPoint, ruler, loopA, loopB, loopMove, trackA, trackB } drag = Drag::none;
        int dragId = -1, dragStart0 = 0, dragTrack0 = 0, dragLen0 = 0, dragX0 = 0, dragY0 = 0;
        int loopTrack = -1;
        juce::TextButton loopTgl { "Bucle" };
        /** Canto de una zona de bucle bajo el raton: la global (en la regla) o la de una pista (franja de arriba). */
        Drag loopEdgeAt (juce::Point<int>, int& track) const;
        void drawLoops (juce::Graphics&);
        static void drawLoopIcon (juce::Graphics&, juce::Rectangle<float>, juce::Colour);
        void setTrackLoop (int track, bool on, int start = -1, int end = -1);
        void setRegion (int start, int end);
        juce::PopupMenu regionMenu();
        void showTrackLoopMenu (int track);
        int dragLane = -1, dragPoint = -1;

        double pxPerTick() const { return barW / seq::ticksPerBar4_4; }
        int tickToX (juce::int64 t) const { return gx() + (int) std::floor ((double) (t - scrollTick) * pxPerTick()); }
        int xToTick (int x) const { return juce::jmax (0, (int) std::floor ((x - gx()) / pxPerTick()) + scrollTick); }
        int snap (int tick) const { const int g = snapTicks(); return (int) (std::floor ((double) tick / g + 0.5) * g); }
        int snapDown (int tick) const { const int g = snapTicks(); return (tick / g) * g; }
        int tracksTop() const { return toolH + rulerH + sectionsH(); }
        int visibleTracks() const;
        int tracksBottom() const { return tracksTop() + visibleTracks() * trackH; }
        int trackAt (int y) const { return (y - tracksTop()) / trackH + scrollTrack; }
        int laneAt (int y) const;
        juce::Rectangle<int> laneRect (int lane) const;
        juce::Rectangle<int> clipRect (const seq::PlaylistClip&) const;
        seq::PlaylistClip* clipAt (juce::Point<int>, bool& edge);
        seq::PlaylistClip* findClip (int id);
        int pointAt (int lane, juce::Point<int>) const;
        float laneValueAt (int lane, int y) const;
        juce::String clipLabel (const seq::PlaylistClip&) const;
        juce::String laneTitle (const seq::SeqAutomation&) const;
        void showClipMenu (int clipId);
        void showAddLaneMenu();
        void timerCallback() override { if (engine.isPlaying() && engine.songMode.load()) repaint(); }
    };
}
