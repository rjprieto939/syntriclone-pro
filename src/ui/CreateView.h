#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"
#include "ui/PlaylistView.h"
#include "ui/DetachWindow.h"
#include "ui/ParamDialog.h"

namespace syntri
{
    class AudioEngine;
    class PluginRack;
    class CreateView;

    /** Etiqueta de pad estilo MPC (A01..D16). */
    inline juce::String padLabel (int pad)
    {
        pad = juce::jlimit (0, 63, pad);
        return juce::String::charToString ((juce::juce_wchar) ('A' + pad / 16)) + juce::String (pad % 16 + 1).paddedLeft ('0', 2);
    }

    /** Pantalla LCD estilo MPC: SEQ, BPM, BAR:BEAT:TICK, TIMING CORRECT, SWING, NOTE REPEAT, motor y MIDI. */
    class MpcLcd : public juce::Component
    {
    public:
        explicit MpcLcd (seq::SequencerEngine& e) : engine (e) {}
        void paint (juce::Graphics&) override;
        /** Mensaje temporal en la ultima linea del LCD (como los avisos de la MPC). */
        void flash (const juce::String& msg) { flashText = msg; flashUntil = juce::Time::getMillisecondCounter() + 2000; repaint(); }

    private:
        juce::String flashText;
        juce::uint32 flashUntil = 0;
        seq::SequencerEngine& engine;
        juce::uint32 lastMidi = 0;
        int midiBlink = 0;
    };

    /** Rejilla de 16 pads (4x4) del banco activo; tambien se tocan con el teclado del PC. */
    class PadGrid : public juce::Component, public juce::SettableTooltipClient, public juce::FileDragAndDropTarget, public juce::DragAndDropTarget, private juce::Timer
    {
    public:
        bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("sample:"); }
        void itemDropped (const SourceDetails& d) override;
        PadGrid (seq::SequencerEngine& e, CreateView& o);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        int padAt (juce::Point<int>) const;
        juce::Rectangle<int> padRect (int i) const;
        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void filesDropped (const juce::StringArray& files, int x, int y) override;

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        int mousePad = -1;
        std::array<float, 64> glow {};
        void timerCallback() override;
    };

    /** Channel Rack / secuenciador por pasos (estilo FL Studio). */
    class ChannelRack : public juce::Component, public juce::DragAndDropTarget, public juce::FileDragAndDropTarget
    {
    public:
        bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("sample:"); }
        void itemDropped (const SourceDetails& d) override { dropFile (juce::File (d.description.toString().substring (7)), d.localPosition.toInt()); }
        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void filesDropped (const juce::StringArray& files, int x, int y) override { for (auto& f : files) dropFile (juce::File (f), { x, y }); }
        void dropFile (const juce::File&, juce::Point<int>);
        ChannelRack (seq::SequencerEngine& e, CreateView& o) : engine (e), owner (o) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        int getIdealHeight() const;
        /** Fila (en pixeles) del canal indicado, para desplazarse hasta el. */
        int rowYOfChannel (int channel) const;
        int scroll = 0;
        /** Medidores de nivel por canal/pad y marca del ultimo sonido tocado desde el controlador (30 Hz). */
        void tickMeters();

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        int paintMode = 0; // al arrastrar: 1 = activar pasos, -1 = borrar
        int stepTool = 0;  // 0 = pasos normales, 1 = ACENTO, 2 = SLIDE (botones de la cabecera)
        juce::Rectangle<int> toolRect (int which) const { return { headerW - 146 + which * 70, 2, 66, 18 }; }
        juce::Rectangle<int> plusRect() const { return { 6, 2, 120, 18 }; }
        juce::Rectangle<int> ledRect (int rowY) const { return { 7, rowY + 6, 15, rowH - 14 }; }
        juce::Rectangle<int> nameRect (int rowY, bool pad) const { return { 133, rowY + 4, pad ? 245 : 130, rowH - 11 }; }
        int knobChannel = -1, knobPad = -1, knobType = 0, knobY0 = 0; float knobV0 = 0;   // perillas de volumen/paneo del canal o pad
        juce::Rectangle<int> msRect (int rowY, int which) const { return { 24 + which * 20, rowY + 6, 18, rowH - 14 }; }   // 0 = M, 1 = S
        juce::Rectangle<int> colourRect (int rowY) const { return { 385, rowY + 4, 8, rowH - 11 }; }
        juce::Rectangle<int> knobRect (int rowY, int type) const;
        static void drawKnob (juce::Graphics&, juce::Rectangle<int>, float norm, bool bipolar, juce::Colour);
    public:
        void mouseUp (const juce::MouseEvent&) override;
    private:
        int lastStep = -1, lastRow = -1;
        std::array<float, 64> chLvl {}, padLvl {};
        int lastHitCount = 0;
        float hitGlow = 0.0f;
        bool isLiveRow (int channel, bool isPad, int note) const;
        struct Row { int channel; int note; juce::String name; bool isPad; };
        std::vector<Row> rows() const;
        juce::Colour rowColour (const Row&) const;
        void showColourMenu (int channel);
        static constexpr int rowH = 34, headerW = 402;
        juce::Rectangle<int> btnRect (int rowY, int which) const; // 0 preset <, 1 preset >, 2 EDIT, 3 cambiar instrumento
        /** Canal con notas grabadas (otras alturas, largas o acordes): ensena su mini piano roll, no los pasos (como FL). */
        bool isRollRow (const Row&) const;
        void drawMiniRoll (juce::Graphics&, juce::Rectangle<int>, const seq::Track&, int first, int vis, juce::Colour) const;
        void toggleStep (const Row&, int step, int forceMode, int special = 0); // special: 1 acento, 2 slide
        int stepAt (int x) const;
        int numSteps() const;
        // pagina de pasos (como FL: con muchos compases el rack muestra unos cuantos y se pasa de pagina)
        int stepPage = 0;
        int visibleSteps() const;
        int firstStep() const;
        juce::Rectangle<int> pageRect (int which) const { return { getWidth() - 8 - (2 - which) * 26, 2, 24, 18 }; }
    };

    /** Selector de patrones por botones (como FL Studio 4) con compases y compas (x/4). */
    class PatternStrip : public juce::Component
    {
    public:
        PatternStrip (seq::SequencerEngine&, CreateView&);
        void resized() override;
        void syncTiming();   // swing y rejilla tambien se cambian arriba
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        static constexpr int btnW = 32, patX0 = 152;
        int first = 0;   // primer patron visible

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        juce::Rectangle<int> prevArea, nextArea, addArea, barsMinus, barsPlus, barsArea, sigArea;
        int visibleCount() const, rightWidth() const;
        juce::TextButton colours { "COLORES" };
        juce::Slider swing { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
        juce::ComboBox grid;
    };

    /** Piano roll de precision (96 PPQ) del canal seleccionado. */
    class PianoRoll : public juce::Component
    {
    public:
        PianoRoll (seq::SequencerEngine& e, CreateView& o);
        /** Desplaza la vista vertical para que se vean las notas de la pista. */
        void focusNotes();
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        bool keyPressed (const juce::KeyPress&) override;

        // Herramientas (como el piano roll de FL Studio)
        enum class Tool { pencil, brush, erase, select, slice, mute };
        void setTool (Tool t) { tool = t; if (onToolChanged) onToolChanged(); repaint(); }
        Tool getTool() const { return tool; }
        std::function<void()> onToolChanged;
        int gridMode = 0;   // 0 = Timing Correct, 1 libre, 2 1/4, 3 1/8, 4 1/16, 5 1/32, 6 1/8T, 7 1/16T
        void zoomH (double factor);
        void zoomV (int delta);
        void fitToPattern();
        void selectAll();
        void deleteSelection();
        void copySelection();
        void paste();
        void duplicateSelection();
        void transposeSelection (int semis);
        void nudgeSelection (int steps);
        void quantizeSelection();
        void legatoSelection();
        void muteSelection();
        int numSelected() const { return (int) sel.size(); }

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        Tool tool = Tool::pencil;
        std::set<int> sel;
        struct Orig { juce::int64 tick; int note, len; };
        std::map<int, Orig> dragOrig;
        juce::Rectangle<int> boxRect;
        int lastLength = 24, brushLastStep = -1;
        std::vector<seq::Note> clipboard;
        juce::int64 clipboardSpan = 0;
        std::vector<seq::Note*> selectedNotes();
        bool applyToTargets (std::function<void (seq::Note&)>);
        double ppt = 0.5;   // pixeles por tick
        int keyH = 12, topNote = 84, scrollTicks = 0;
        static constexpr int keysW = 46, velH = 60;
        enum class Drag { none, move, resize, velocity, autoPoint, box, brush, erase } drag = Drag::none;
        juce::String autoParam;   // carril inferior: "" = velocidad; si no, automatizacion del canal
        int autoPointIdx = -1;
        void showLaneMenu();
        seq::SeqAutomation* autoLane (bool create);
        juce::String laneTitle() const;
        int dragNoteId = -1;
        int auditionNote = -1, auditionChannel = -1;   // tecla del piano pulsada con el raton (se escucha)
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

    /** Piano roll con su barra de herramientas (lapiz, pincel, borrador, seleccion, cortar, silenciar,
        rejilla, zoom, cuantizar, legato, duplicar...) y boton para verlo en una ventana aparte. */
    class PianoRollPanel : public juce::Component
    {
    public:
        PianoRollPanel (PianoRoll&, CreateView&);
        void resized() override;
        void paint (juce::Graphics&) override;
        void syncTools();
        /** Lista de canales del rack (bateria incluida) para elegir cual se edita. */
        void syncChannels();

    private:
        PianoRoll& roll;
        CreateView& owner;
        juce::OwnedArray<juce::TextButton> toolBtns;
        juce::ComboBox gridBox, chanBox;
        int chanListCount = -1, chanListSel = -1;
        juce::TextButton zhOut { "-" }, zhIn { "+" }, zvOut { "v" }, zvIn { "^" }, fitBtn { "Ajustar" }, quantBtn { "Cuantizar" }, legatoBtn { "Legato" },
                         dupBtn { "Duplicar" }, delBtn { "Borrar" }, muteBtn { "Silenciar" }, selAllBtn { "Todo" }, winBtn { "Ventana" };
        juce::Label zoomLbl { {}, "Zoom" };
    };

    /** Vista Crear: consola MPC + Channel Rack + pads + piano roll. */
    class CreateView : public juce::Component, private juce::Timer, private juce::ChangeListener, private juce::ScrollBar::Listener
    {
    public:
        explicit CreateView (seq::SequencerEngine&);
        ~CreateView() override;

        std::function<void()> onPlay, onStop, onRecord, onPlayStart;
        std::function<void()> onAddVsti, onRenderToWave, onRenderToMultitrack, onExportMidi, onExportStems;
        /** Las maquinas de estudio como VST3 (submenu); canal a sustituir, o -1 para uno nuevo. */
        std::function<juce::PopupMenu (int)> machineMenu;
        std::function<void (const juce::String&)> onControllerMapChanged;
        std::function<void (int pad)> onLoadPadSample;
        std::function<void (int pad, const juce::File&)> onPadFileDropped;
        std::function<void()> onNewProject, onOpenProject, onSaveProject, onSaveProjectAs;
        void showPadMenu (int pad);
        /** Captura del piano roll editando un canal (para las capturas de prueba de la interfaz). */
        juce::Image pianoRollSnapshot (int channel, int w, int h);
        juce::AudioFormatManager* formats = nullptr;   // lo asigna la ventana principal
        AudioEngine* audioEngine = nullptr;        // para SAMPLEAR (toma de la salida / entradas)
        void openChopEditor (int fromPad = -1);
        void editPadSample (int pad);
        void loadFolderToPads (int firstPad);
        void showPadParams (int pad);

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;
        bool keyStateChanged (bool isKeyDown) override;

        void edited();              // la UI cambio la secuencia: publicar al motor
        // ---- Deshacer / rehacer de la seccion Crear (instantaneas de secuencias y playlist)
        bool canUndo() const noexcept { return ! undoStack.empty(); }
        bool canRedo() const noexcept { return ! redoStack.empty(); }
        void undo();
        void redo();
        void clearHistory();
        std::function<void()> onHistoryChanged;
        void transposeTrack (int semitones);
        void selectChannel (int c);
        void showChannelMenu (int channel);
        void refreshAll();
        /** Nombre corto del canal del rack (instrumento y preset). */
        juce::String channelName (int channel) const;
        /** PAT / SONG: el PLAY reproduce el patron o la cancion (Playlist). */
        void setSongMode (bool song);
        /** Bucle de lo que toca PLAY: la cancion en modo SONG, el patron en modo PAT. */
        bool isLooping() const;
        void setLooping (bool on);
        void toggleLoop() { setLooping (! isLooping()); }
        void syncModeToView();
        /** Renderiza cada canal (y cada pad si splitPads) al multipista. */
        std::function<void (bool splitPads)> onExportChannelsToMultitrack;
        /** Renderiza cada pista de la Playlist (con su nombre) a su propia pista del multipista. */
        std::function<void()> onExportPlaylistTracks;
        /** Abre la muestra de un pad en la vista de Onda (todos los efectos) para devolverla luego al pad. */
        std::function<void (int pad)> onEditPadInWave;
        /** Abre la muestra de un canal Sampler en la vista de Onda. */
        std::function<void (int channel)> onEditChannelInWave;
        /** Abre los efectos (VST3 / nativos) de un canal: 0 pads, 1..63 canales, 64 salida maestra. */
        std::function<void (int index)> onOpenChannelFx;
        /** Cadena de efectos de un canal (64 = maestro), o nullptr si no tiene. */
        std::function<PluginRack* (int index)> fxRackFor;
        /** Cargar un VSTi en un canal existente (cambiar el instrumento del canal). */
        std::function<void (int channel)> onReplaceWithVsti;
        void showInstrumentPicker (int channel);   // channel = -1: canal nuevo
        void openChannelEditor (int channel);
        /** Ventana de ajustes del pad (onda con inicio/final, envolvente, filtro, efectos), como la de un canal de FL. */
        void openPadEditor (int pad);
        void showProgramBrowser();
        void showSampleRecorder();
        void showLoopResynth();
        /** Anade un insert nativo (p. ej. "reverb") a un canal; lo conecta la ventana principal. */
        std::function<void (int channel, const juce::String& nativeId)> onAddChannelInsert;
        /** Efectos de un estilo: (canal 0..63 o 64 = maestro, "id:param=valor,...;id2:..."). Los pone la ventana principal. */
        std::function<void (const std::vector<std::pair<int, juce::String>>&)> onApplyStyleFx;
        /** Ventana ESTILOS: beat completo por genero (bateria, instrumentos, efectos y cancion). */
        void showStyles();
        /** Abre el canal en el piano roll para editar sus notas. */
        void openInPianoRoll (int channel, bool bigWindow = false);
        void showGrooveWindow();
        /** Mensaje breve en la pantalla LCD (p. ej. "GUARDADO"). */
        void notify (const juce::String& text);
        void showMpcMixer();
        void showTrackCopy();
        /** Submenu de groove para un canal (rack). */
        juce::PopupMenu grooveMenuForChannel (int channel);
        /** Carga un kit de caja de ritmos nativa (808/909/707) en los 16 pads de un banco. */
        void loadKitToPads (const juce::String& typeId, const juce::String& preset, int bank);
        void stepPreset (int channel, int delta, int absoluteIndex = -1);
    public:
        /** Botones del controlador (MPK): 0 << 1 >> 2 STOP 3 PLAY 4 REC; PROG CH elige el preset del canal. */
        void controllerTransport (int button);
        void controllerProgram (int program);
    private:

    private:
        seq::SequencerEngine& engine;
        MpcLcd lcd;
        PadGrid pads;
        ChannelRack rack;
        PianoRoll roll;
        PianoRollPanel rollPanel;
        PatternStrip patternStrip { engine, *this };
        juce::Slider noteVar { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
        juce::TextButton noteVarModeBtn { "TUNE" };
        juce::Label noteVarLabel;
        juce::TextButton noteVarApplyBtn { "APLICAR" }, padMuteBtn { "PAD MUTE" }, programsBtn { "PROGRAMAS" }, sampleRecBtn { "SAMPLEAR" }, kitBuilderBtn { "CREAR KIT" };
        juce::Slider masterFader { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
        juce::Label masterLabel;
        juce::Slider metroVol { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        bool bottomOpen = false;   // el piano roll / playlist solo se ve cuando se activa
        void setBottomOpen (bool);
        void applyNoteVariation();
    public:
        /** Ventana de cuantizar (rejilla, fuerza, swing, ventana, inicios/finales, solo una nota). */
        void showQuantizeWindow();
        /** Calibra la latencia de grabacion: tocas un pad con cada clic del metronomo. */
        void showCalibration();
        std::function<void (float)> onCalibrated;   // ms de ajuste medidos (positivo = las notas llegaban tarde)
    private:
    public:
        void setSwing (int);
        void setGrid (int index);
        void selectSequence (int index);
        void newSequence (bool cloneCurrent);
        void setBars (int bars);
    private:
        PlaylistView playlist;
        struct Snapshot { std::vector<seq::Sequence> seqs; seq::Song song; int current = 0; };
        std::vector<Snapshot> undoStack, redoStack;
        Snapshot lastState;
        juce::uint32 lastPushMs = 0;
        Snapshot capture() const;
        void restore (const Snapshot&);
        juce::TextButton undoBtn { juce::CharPointer_UTF8 ("\xe2\x86\xb6 Deshacer") }, redoBtn { juce::CharPointer_UTF8 ("\xe2\x86\xb7 Rehacer") },
                         octDownBtn { "OCT -" }, octUpBtn { "OCT +" }, trDownBtn { juce::CharPointer_UTF8 ("\xe2\x96\xbc 8va") },
                         trUpBtn { juce::CharPointer_UTF8 ("\xe2\x96\xb2 8va") };
        juce::Label octLbl;
        // Ventanas aparte a tamano completo: 0 Channel Rack, 1 piano roll, 2 Playlist
        std::array<std::unique_ptr<DetachWindow>, 3> detached;
        juce::TextButton windowsBtn { "Ventanas" }, browserBtn { "Samples" };
        juce::Label dockedNote;
    public:
        void detachPanel (int which);
        /** Canal Sampler nuevo con el sonido del archivo (navegador de samples / arrastrar). */
        int newSamplerChannel (const juce::File&);
        /** Una secuencia terminada (un audio por pista, todos igual de largos) al final de la Playlist: un patron con su nombre y un bloque por pista. */
        bool importSequence (const juce::Array<juce::File>&, const juce::String& name, double bpm, int bars, int beats);
        /** Cambia la muestra de un canal Sampler (si el canal no es Sampler, crea uno nuevo). */
        bool setChannelSample (int channel, const juce::File&);
        void showSampleBrowser();
        /** Creador de kits propios para los pads. */
        void showKitBuilder();
        /** XTRAKER (stems con IA, clon exacto): archivo a abrir (o vacio) y si se clona al terminar. Lo conecta la ventana principal. */
        std::function<void (const juce::File&, bool clone)> onXtraker;
        /** Clonar un audio (loop): con Xtraker si esta disponible, si no con el clonador de bateria clasico. */
        void cloneAudio (const juce::AudioBuffer<float>&, double rate, const juce::String& name);
        /** Canal Sampler nuevo con un audio (p. ej. pegado desde el editor de onda o el multipista). */
        int newSamplerChannel (juce::AudioBuffer<float> audio, double rate, const juce::String& name);
        /** Clonador de loops de bateria (opcionalmente con un loop ya cargado). */
        void showDrumCloner (const juce::AudioBuffer<float>* loop = nullptr, double rate = 44100.0, const juce::String& name = {});
        juce::PopupMenu programMenu();
        void attachPanel (int which);
        bool isDetached (int which) const { return detached[(size_t) which] != nullptr; }
    private:
        /** Pestana vertical que queda al esconder PATRON Y MOTOR. */
        struct SideTab : public juce::Button
        {
            SideTab() : juce::Button ("PATRON Y MOTOR") {}
            void paintButton (juce::Graphics& g, bool over, bool down) override
            {
                theme::drawPill (g, getLocalBounds().toFloat(), theme::wave, false, over, down);
                g.setColour (theme::wave.interpolatedWith (theme::text, 0.3f));
                g.setFont (theme::uiFont (10.5f, true));
                juce::Graphics::ScopedSaveState ss (g);
                g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, 0, 0).translated (0.0f, (float) getHeight()));
                g.drawText ("PATRON Y MOTOR", 0, 0, getHeight(), getWidth(), juce::Justification::centred);
            }
        } showEngineTab;
        juce::TextButton hideEngineBtn { "ESCONDER >" };
        bool engineHidden = false;
        std::vector<std::pair<juce::Rectangle<int>, juce::String>> groups;   // marcos con titulo
        juce::Rectangle<int> padPanel;
        void layoutRack (juce::Rectangle<int>);
        void updateDockedPanels();
        juce::Rectangle<int> rackArea, bottomArea;
        juce::TextButton rollTab { "PIANO ROLL" }, playlistTab { "PLAYLIST (CANCION)" }, songBtn { "PAT / SONG" };
        juce::ScrollBar rackScroll { true };

        juce::TextButton playStartBtn { "PLAY START" }, playBtn { "PLAY" }, stopBtn { "STOP" }, recBtn { "REC" },
                         overdubBtn { "OVERDUB" }, eraseBtn { "ERASE" }, repeatBtn { "NOTE REPEAT" }, latchBtn { "LATCH" },
                         tapBtn { "TAP" }, metroBtn { "METRONOMO" }, metroRecBtn { "SOLO REC" }, loopBtn { "BUCLE" }, followBtn { "= TC" },
                         addChannelBtn { "+ Canal" }, chopBtn { "Chop..." }, renderBtn { "Renderizar..." }, projectBtn { "Proyecto..." }, newSeqBtn { "+" }, quantizeBtn { "Cuantizar pista" }, shuffleBtn { "SHUFFLE" };
        std::array<juce::TextButton, 4> bankBtns;
        // Barra de herramientas musicales
        juce::TextButton arpBtn { "ARP" }, arpLatchBtn { "LATCH" }, scaleBtn { "ESCALA" }, fixScaleBtn { "A escala" },
                         melodyBtn { "Melodia..." }, grooveBtn { "GROOVE..." }, mixerBtn { "MIXER" }, chordGenBtn { "Acordes..." }, chordFixBtn { "Corregir acordes" }, patternsBtn { "Patrones..." }, stylesBtn { "ESTILOS..." }, fillsBtn { "Fills..." }, clonerBtn { "CLONAR LOOP" }, xtrakerBtn { "XTRAKER" }, importMidiBtn { "Importar .mid" },
                         generateBtn { "GENERAR" }, cloneMenuBtn { "CLONAR" };
        juce::ComboBox arpModeBox, arpOctBox, arpDivBox, rootBox, scaleBox;
        juce::Slider arpGate { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        int ensureMelodicChannel();
        void putNotes (int channel, std::vector<seq::Note> notes, bool replace);
        void showMelodyGenerator();
        void showChordGenerator();
        void addLivePreview (ParamDialog::Callbacks&);
        void showSynthEditor (int channel);
        /** Panel del instrumento del canal (sinte nativo, caja de ritmos...) para la ventana del canal; nullptr si no tiene. */
        juce::Component* createInstrumentPanel (int channel);
        friend class PianoRollPanel;
        friend class ChannelSettings;
        friend class PadSettings;
        juce::Component::SafePointer<juce::Component> browserWindow;
        std::unique_ptr<juce::Component> dockedBrowser;   // navegador de samples acoplado a la izquierda
        void setBrowserDocked (bool);
    public:
        /** Graba automatizacion del canal mientras se graba (REC/OVERDUB). param: "vol", "pan", "p:<id>", "vst:<n>". */
        void recordAutomation (int channel, const juce::String& param, float normalized);
        /** Graba en la secuencia (en tiempo real) que un pad se muteo o desmuteo. */
        void recordPadMute (int pad, bool muted);
        void recordPadMuteAt (int pad, bool muted, juce::int64 tick);
        void scrollRack (int pixels);
        void revealChannel (int channel);
    private:
        void importMidi();
        std::unique_ptr<juce::FileChooser> chooser;
        seq::ControllerMap customMap;
        void selectCurrentMap();
        juce::Slider colourSlider;
        juce::ComboBox tcBox, repeatBox, engineBox, mapBox, levelsBox, seqBox, barsBox, countInBox, velBox;
        juce::Slider swing { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                     tempo { juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft },
                     strength { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::Label swingLbl { {}, "Swing" }, tempoLbl { {}, "BPM" }, strengthLbl { {}, "Fuerza" };
        std::vector<double> taps;
        bool wasRecording = false, autoDirty = false;
        int lastLiveHits = 0; juce::String lastLiveWhat;
        std::map<juce::String, juce::int64> autoLastTick;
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
