#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** Playlist (modo cancion, estilo FL Studio): bloques de patrones en pistas, arreglos por canal,
        rejilla con cuantizacion y carriles de automatizacion de la cancion. */
    class PlaylistView : public juce::Component, private juce::Timer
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
        juce::ComboBox snapBox;
        juce::TextButton songBtn { "MODO CANCION" }, playSongBtn { "PLAY CANCION" }, stopSongBtn { "STOP" }, recSongBtn { "REC" }, quantBtn { "Cuantizar" }, autoBtn { "+ Automatizacion" },
                         splitBtn { "Dividir por canales" }, exportBtn { "Canales -> Multipista" },
                         grooveBtn { "Groove" }, structBtn { "Estructura" };
        static constexpr int sectionH = 18;
        int sectionsH() const { const auto& s = engine.getSong(); return s.showSections && ! s.sections.empty() ? sectionH : 0; }
        void showStructureMenu();
        void showSectionMenu (int section, int bar);

        double barW = 48.0;              // pixeles por compas
        int trackH = 26, scrollTick = 0, scrollTrack = 0, selectedId = -1;
        static constexpr int headerW = 150, toolH = 30, rulerH = 20, laneH = 54;

        // arrastre
        enum class Drag { none, move, resize, autoPoint } drag = Drag::none;
        int dragId = -1, dragStart0 = 0, dragTrack0 = 0, dragLen0 = 0, dragX0 = 0, dragY0 = 0;
        int dragLane = -1, dragPoint = -1;

        double pxPerTick() const { return barW / seq::ticksPerBar4_4; }
        int tickToX (juce::int64 t) const { return headerW + (int) std::floor ((double) (t - scrollTick) * pxPerTick()); }
        int xToTick (int x) const { return juce::jmax (0, (int) std::floor ((x - headerW) / pxPerTick()) + scrollTick); }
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
        static juce::Colour colourFor (int seq, int channel)
        {
            const double h = seq * 0.13 + (channel >= 0 ? channel * 0.071 : 0.0);
            return juce::Colour::fromHSV ((float) (h - std::floor (h)), channel >= 0 ? 0.45f : 0.55f, 0.85f, 1.0f);
        }
    };
}
