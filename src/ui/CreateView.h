#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** Pantalla LCD estilo MPC: SEQ, BPM, BAR:BEAT:TICK, TIMING CORRECT, SWING, NOTE REPEAT, motor y MIDI. */
    class MpcLcd : public juce::Component
    {
    public:
        explicit MpcLcd (seq::SequencerEngine& e) : engine (e) {}
        void paint (juce::Graphics&) override;

    private:
        seq::SequencerEngine& engine;
        juce::uint32 lastMidi = 0;
        int midiBlink = 0;
    };

    /** Rejilla de 16 pads (4x4) del banco activo; tambien se tocan con el teclado del PC. */
    class PadGrid : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        PadGrid (seq::SequencerEngine& e, CreateView& o);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        int padAt (juce::Point<int>) const;
        juce::Rectangle<int> padRect (int i) const;

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        int mousePad = -1;
        std::array<float, 64> glow {};
        void timerCallback() override;
    };

    /** Channel Rack / secuenciador por pasos (estilo FL Studio). */
    class ChannelRack : public juce::Component
    {
    public:
        ChannelRack (seq::SequencerEngine& e, CreateView& o) : engine (e), owner (o) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        int getIdealHeight() const;
        int scroll = 0;

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        int paintMode = 0; // al arrastrar: 1 = activar pasos, -1 = borrar
        int lastStep = -1, lastRow = -1;
        struct Row { int channel; int note; juce::String name; bool isPad; };
        std::vector<Row> rows() const;
        static constexpr int rowH = 24, headerW = 190;
        void toggleStep (const Row&, int step, int forceMode);
        int stepAt (int x) const;
        int numSteps() const;
    };

    /** Piano roll de precision (96 PPQ) del canal seleccionado. */
    class PianoRoll : public juce::Component
    {
    public:
        PianoRoll (seq::SequencerEngine& e, CreateView& o);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        double ppt = 0.5;   // pixeles por tick
        int keyH = 12, topNote = 84, scrollTicks = 0;
        static constexpr int keysW = 46, velH = 60;
        enum class Drag { none, move, resize, velocity } drag = Drag::none;
        int dragNoteId = -1;
        juce::int64 dragTick0 = 0;
        int dragNote0 = 0, dragLen0 = 0, dragX0 = 0, dragY0 = 0;
        juce::Rectangle<int> gridArea() const;
        juce::Rectangle<int> velArea() const;
        juce::int64 xToTick (int x) const;
        int tickToX (juce::int64 t) const;
        int yToNote (int y) const;
        int noteToY (int n) const;
        int snapTicks() const;
        seq::Track* track();
        seq::Note* noteAt (juce::Point<int>, bool& onEdge);
    };

    /** Vista Crear: consola MPC + Channel Rack + pads + piano roll. */
    class CreateView : public juce::Component, private juce::Timer, private juce::ChangeListener, private juce::ScrollBar::Listener
    {
    public:
        explicit CreateView (seq::SequencerEngine&);
        ~CreateView() override;

        std::function<void()> onPlay, onStop, onRecord, onPlayStart;
        std::function<void()> onAddVsti, onRenderToWave, onRenderToMultitrack, onExportMidi;
        std::function<void (const juce::String&)> onControllerMapChanged;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;
        bool keyStateChanged (bool isKeyDown) override;

        void edited();              // la UI cambio la secuencia: publicar al motor
        void selectChannel (int c);
        void showChannelMenu (int channel);
        void refreshAll();

    private:
        seq::SequencerEngine& engine;
        MpcLcd lcd;
        PadGrid pads;
        ChannelRack rack;
        PianoRoll roll;
        juce::ScrollBar rackScroll { true };

        juce::TextButton playStartBtn { "PLAY START" }, playBtn { "PLAY" }, stopBtn { "STOP" }, recBtn { "REC" },
                         overdubBtn { "OVERDUB" }, eraseBtn { "ERASE" }, repeatBtn { "NOTE REPEAT" }, latchBtn { "LATCH" },
                         tapBtn { "TAP" }, metroBtn { "METRONOMO" }, loopBtn { "BUCLE" }, followBtn { "= TC" },
                         addChannelBtn { "+ Canal" }, renderBtn { "Renderizar..." }, newSeqBtn { "+" }, quantizeBtn { "Cuantizar pista" };
        std::array<juce::TextButton, 4> bankBtns;
        // Barra de herramientas musicales
        juce::TextButton arpBtn { "ARP" }, arpLatchBtn { "LATCH" }, scaleBtn { "ESCALA" }, fixScaleBtn { "Corregir a escala" },
                         melodyBtn { "Generar melodia..." }, patternsBtn { "Patrones MIDI..." }, importMidiBtn { "Importar .mid..." };
        juce::ComboBox arpModeBox, arpOctBox, arpDivBox, rootBox, scaleBox;
        juce::Slider arpGate { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        int ensureMelodicChannel();
        void putNotes (int channel, std::vector<seq::Note> notes, bool replace);
        void showMelodyGenerator();
        void importMidi();
        std::unique_ptr<juce::FileChooser> chooser;
        juce::ComboBox tcBox, repeatBox, engineBox, mapBox, levelsBox, seqBox, barsBox, countInBox;
        juce::Slider swing { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                     tempo { juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft },
                     strength { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::Label swingLbl { {}, "SWING" }, tempoLbl { {}, "BPM" }, strengthLbl { {}, "FUERZA" };
        std::vector<double> taps;
        std::set<int> kbdHeld;
        bool repeatHeldByKey = false;

        void timerCallback() override;
        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void scrollBarMoved (juce::ScrollBar*, double v) override { rack.scroll = (int) v; rack.repaint(); }
        void applyKnobs();
        juce::uint32 lastKnobChanges = 0;
        static int keyToPad (int keyCode);
    };
}
