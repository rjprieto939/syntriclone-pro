#pragma once
#include <set>
#include <map>
#include "seq/Sequencer.h"
#include "ui/xtraker/XtrakerSession.h"
#include "ui/rtconsole/RtConsoleView.h"
#include "ui/rtconsole/RtTapeView.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;
    class AudioEngine;

    /** XTRAKER dentro de XStudio: separacion de stems con IA (el mismo motor y modelos de la app
        Xtraker), mesa de mezcla con su cadena de efectos de estudio, editor de notas con
        re-sintesis (afinacion, formantes, duracion, volumen, auto-pitch), analisis de tempo /
        tonalidad / acordes, generador de armonias y exportacion (mezcla, stems y partituras MIDI).
        Todo se conecta con XStudio: stems al Channel Rack, al multipista o a los pads, notas al
        Piano Roll, bateria al clonador e instrumental listo para grabar encima. */
    class XtrakerStudio : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
    {
    public:
        XtrakerStudio (seq::SequencerEngine&, CreateView&, AudioEngine*, juce::AudioFormatManager&);
        ~XtrakerStudio() override;
        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;
        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void filesDropped (const juce::StringArray&, int, int) override;

        /** Pone archivos de audio en pistas nuevas del multipista (lo conecta la ventana principal). */
        std::function<void (const juce::Array<juce::File>&, const juce::StringArray& names, double bpm)> onToMultitrack;
        /** Abre un audio en el editor de onda de XStudio. */
        std::function<void (const juce::File&)> onEditInWave;

        // ---- API (tambien para las pruebas)
        void startSeparation (const juce::File& song);
        bool isPlayingAudio() const { return player.isPlaying(); }
        void showConsoleTab (bool on);
        /** Racks de inserts (VST / nativos) por stem: los pone la ventana principal (sesion, id del stem, nombre, crear). */
        std::function<TrackInsertProcessor* (const juce::File& sessionDir, const juce::String& stemId, const juce::String& name, bool create)> insertFor;
        std::function<void (const juce::File& sessionDir, const juce::String& stemId, const juce::String& name)> openInserts;
        /** Mesa de la sala: 0 mesa simple, 1 RETRACKER analogica, 2 RT-16D digital. */
        void setConsoleMode (int mode, bool announce = true);
        int getConsoleMode() const { return consoleMode; }
        void attachInserts();
        bool isBusy() const { return busyCall != -1 || player.isLoading(); }
        juce::String getStatus() const { return statusText; }
        bool openSession (const juce::File& dir);
        xtk::Session& getSession() { return session; }
        int selectedStem() const { return selected; }
        void selectStem (int);
        /** Integraciones con XStudio (devuelven cuantos elementos se crearon). */
        int stemsToRack (bool onlyAudible = true);
        int stemsToPads (int firstPad);
        int notesToPianoRoll (int stemIndex, const juce::String& synthId);
        /** Bateria por canales: cada pieza (bombo, caja, palmas, charles, toms, platos...) en su canal del
            Channel Rack con sus golpes como notas MIDI. Usa los stems de piezas (preset Estudio) si existen. */
        int drumsToRackChannels();
        /** CLON EXACTO al Channel Rack: cada parte separada con su audio real (la suma es el loop
            original), alineada al primer tiempo y al BPM exacto, mas canales MIDI silenciados con los
            golpes de cada pieza de bateria y las notas del bajo para editar. */
        void cloneToRack();
        /** Abre un loop y lo clona al terminar la separacion (lo usa "Clonar loop" de CREAR). */
        void cloneFile (const juce::File&);
        /** MIDI de la bateria con una pista por pieza (mapa General MIDI). */
        bool exportDrumMidi (const juce::File&);
        void setProjectTempo();

        class LaneView;
        class NoteEditor;
        class StemStrip;
        class FxEditor;

    private:
        friend class LaneView;
        friend class NoteEditor;
        friend class StemStrip;
        friend class FxEditor;
        seq::SequencerEngine& engine;
        CreateView& owner;
        AudioEngine* audio;
        juce::AudioFormatManager& formats;
        xtk::Session session;
        xtk::StemPlayer player;
        int selected = -1;
        int busyCall = -1;
        juce::String busyWhat;
        float busyPct = 0.0f;
        juce::String busyMsg;
        bool notesView = false;
        int renderCounter = 0;
        bool pendingClone = false;

        // cabecera
        juce::TextButton openBtn { "ABRIR CANCION..." }, fromWaveBtn { "Desde Onda" }, sessionsBtn { "Sesiones" }, separateBtn { "SEPARAR" },
                         cancelBtn { "Cancelar" }, engineBtn { "Motor" }, playBtn { "PLAY" }, stopBtn { "STOP" }, loopBtn { "LOOP" },
                         viewBtn { "NOTAS" }, exportBtn { "EXPORTAR" };
        juce::ComboBox presetBox;
        juce::ToggleButton dereverbBtn { "Quitar reverb" }, denoiseBtn { "Quitar ruido" };
        // produccion (acciones de un clic)
        juce::TextButton cloneBtn { "CLON EXACTO > CHANNEL RACK" }, drumChansBtn { "BATERIA POR CANALES (con MIDI)" }, instToMtBtn { "INSTRUMENTAL > MULTIPISTA (grabar encima)" }, acapellaBtn { "ACAPELLA > MULTIPISTA" },
                         stemsRackBtn { "STEMS > CHANNEL RACK" }, stemsMtBtn { "STEMS > MULTIPISTA" }, stemsPadsBtn { "STEMS > PADS MPC" },
                         drumsClonerBtn { "BATERIA > CLONADOR" }, notesPrBtn { "NOTAS > PIANO ROLL" }, tempoBtn { "BPM / TONO AL PROYECTO" },
                         detectBtn { "DETECTAR NOTAS" }, applyBtn { "APLICAR CAMBIOS (re-sintetizar)" }, harmonyBtn { "ARMONIA..." },
                         snapBtn { "AJUSTAR A LA ESCALA" }, resetNotesBtn { "Restablecer notas" }, analyzeBtn { "Analizar" };
        juce::Slider pitchS, formantS, gainS, vibratoS, strengthS, speedS;
        juce::Label pitchL, formantL, gainL, vibratoL, strengthL, speedL, infoLabel;
        std::unique_ptr<LaneView> lanes;
        std::unique_ptr<NoteEditor> notes;
        juce::Viewport mixerView;
        juce::Component mixerContent;
        std::vector<std::unique_ptr<StemStrip>> strips;
        std::unique_ptr<StemStrip> masterStrip;
        std::unique_ptr<juce::FileChooser> chooser;
        // consola analogica RETRACKER (la mesa de mezcla de XTRAKER)
        rtc::TapeMachine tape;            // grabadora RT-8 (antes que la consola: se destruye despues)
        rtc::TapeSettings tapeSettings;
        rtc::Console console;
        rtui::ConsoleModel consoleModel;
        std::unique_ptr<rtui::ConsoleView> consoleView;
        std::unique_ptr<rtui::TapeUnit> tapeUnit;
        void setupTape();
        void tapeTracksRecorded (const std::set<int>& tracks);
        void tapeMixdown();
        void tapeToDaw();
        void tapeErase (const std::set<int>& tracks);
        int stemIndexOf (const juce::String& id) const;
        juce::TextButton tabTracks { "PISTAS" }, tabConsole { "CONSOLA DE MEZCLA" };
        bool consoleTab = false, consoleDirty = false;
        juce::uint32 consoleDirtyAt = 0;
        juce::File referenceFile;
        juce::Rectangle<int> tabArea;
        void buildConsole();
        void saveConsole();
        void pickReference();
        void toggleReferenceAB();
        void matchReference();
        /** mezcla de la consola (o un canal con su sonido de consola) a un WAV de 24 bits, en segundo plano */
        void renderConsoleTo (const juce::File& out, int onlyChannel, std::function<void (bool)> then);
    public:
        /** pestana de la consola (tambien para las pruebas / capturas) */
        rtc::Console& getConsole() { return console; }
        rtui::ConsoleModel& getConsoleModel() { return consoleModel; }
    private:
        juce::Rectangle<int> headerArea, inspectorArea, statusArea;
        bool engineInfoAsked = false;
        juce::String engineState = "Motor de Xtraker: sin iniciar";
        bool engineOk = false;
        std::set<int> dirtyNotes;
        std::map<int, int> fxPending;   // stem -> id de llamada en curso

        void askEngineInfo();
        void showEngineMenu();
        void showSessionsMenu();
        void showExportMenu();
        void onSeparated (const juce::var& result, const juce::File& dir, const juce::File& src);
        /** Carga los stems en segundo plano; 'then' se ejecuta cuando ya suenan. */
        void afterSessionLoaded (std::function<void()> then = {});
        /** Calidad de la bateria por piezas segun el selector RAPIDO / EQUILIBRADO / ESTUDIO
            ("auto" = maxima con tarjeta grafica, punto medio en CPU). */
        juce::String drumQuality() const { return presetBox.getSelectedId() == 1 ? "fast" : presetBox.getSelectedId() == 3 ? "max" : "auto"; }
        void runAnalysis();
        void rebuildStrips();
        void syncMix();
        void layoutMixer();
        double deviceRate() const;
        void busy (const juce::String& what, int callId);
        void done (const juce::String& message, bool error = false);
        void printFx (int stem);
        void detectNotes (int stem, std::function<void()> then = {});
        void applyNoteEdits (int stem);
        void editSelectedNotes (const std::function<void (juce::DynamicObject&)>&);
        void syncNoteInspector();
        void makeHarmony (const juce::String& interval, bool below);
        juce::File exportMixTo (const juce::File& out, std::function<bool (const xtk::Stem&)> include, std::function<void (bool)> then);
        void sendMixToMultitrack (std::function<bool (const xtk::Stem&)> include, const juce::String& name);
        void showFxEditor (int stem, int fxIndex);
        void showStemMenu (int stem);
        juce::String statusText, loadingMsg;
        int meterTail = 0;
        int consoleMode = 1;
        juce::Rectangle<int> titleProduce, titleNotes;
        static int UiPrefsPreset();
        void timerCallback() override;
        struct DrumPart { juce::String name; int gmNote = 36; std::vector<std::pair<double, int>> hits; juce::AudioBuffer<float> sample; double rate = 44100.0; };
        std::vector<DrumPart> analyseDrums();
    };
}
