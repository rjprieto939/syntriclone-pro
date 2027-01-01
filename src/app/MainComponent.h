#pragma once
#include "app/MachineTake.h"
#include "gui/Asr10Studio.h"
#include "plugin/Sp12Editor.h"
#include "plugin/Xs81Editor.h"
#include "plugin/Xs50Editor.h"   // pestana XS-50
#include "plugin/KingstonEditor.h"   // pestana KINGSTON
#include "plugin/RomWaves.h"   // pestanas M1, TR-707, HR-16, MPC60, Proteus, U-110 y DX100
#include "../../plugins/RomStudio/src/plugin/RomProcessors.h"
#include "../../plugins/B16Studio/src/plugin/B16Processor.h"   // grabadora de cinta B-16
#include "../../plugins/Mixer1604/src/plugin/MixerProcessor.h"   // consola 1604
#include "plugin/Xs01Editor.h"   // pestana XS-01   // pestana XS-81   // sala XS-12 Turbo (mismo procesador y panel que el VST3)
#include "ui/rtconsole/RackConsole.h"
#include "seq/MixAssistant.h"
#include "ui/AudioMidiSettings.h"
#include "core/ControlSurface.h"
#include "core/AudioEngine.h"
#include "core/WaveDocument.h"
#include "ui/WaveformView.h"
#include "ui/MultitrackView.h"
#include "ui/TransportBar.h"
#include "ui/CreateView.h"
#include "ui/StudioNav.h"
#include "core/Processing.h"
#include "core/Session.h"
#include "core/PluginHost.h"
#include "core/LivePreview.h"
#include "seq/Sequencer.h"

namespace syntri
{
    class StatusBar : public juce::Component
    {
    public:
        void setTexts (const juce::StringArray& t) { if (t != texts) { texts = t; repaint(); } }
        void paint (juce::Graphics&) override;

    private:
        juce::StringArray texts;
    };

    class MainComponent : public juce::Component,
                          public juce::FileDragAndDropTarget,
                          public juce::ApplicationCommandTarget,
                          public juce::MenuBarModel,
                          public xstudio::BigScreen,
                          private juce::ChangeListener
    {
    public:
        /** Abre una sala del estudio (StudioNav::Section). */
        void openSection (int s) { if (s >= 10) showMachine (s - 10); else setSection (s); }
        juce::AudioIODeviceCallback& audioEngineForTests() { return engine; }
        void injectMidiForTests (const juce::MidiMessage& m) { auto mm = m; mm.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001); asrMidi.handleIncomingMidiMessage (nullptr, mm); }
        /** Modo de comprobacion: guarda capturas de los paneles (variable XSTUDIO_SNAPSHOTS = carpeta). */
        void runUiSnapshots (const juce::File& dir);
        /** Prueba de extremo a extremo de XTRAKER (variable XSTUDIO_XTRAKER_TEST = loop.wav;carpeta): separa, clona al rack
            y comprueba que la suma de los canales de audio sea el loop original. Escribe xtraker_test.txt y sale. */
        void runXtrakerTest (const juce::File& loop, const juce::File& outDir);
        /** Prueba (XSTUDIO_MIDI_TEST): pista MIDI con sinte nativo, clip dibujado, toma grabada y render. */
        void runMidiTrackTest (const juce::File& outDir);
        explicit MainComponent (juce::ApplicationCommandManager&);
        ~MainComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        // ApplicationCommandTarget
        juce::ApplicationCommandTarget* getNextCommandTarget() override { return nullptr; }
        void getAllCommands (juce::Array<juce::CommandID>&) override;
        void getCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&) override;
        bool perform (const InvocationInfo&) override;

        // MenuBarModel
        juce::StringArray getMenuBarNames() override;
        juce::PopupMenu getMenuForIndex (int index, const juce::String& name) override;
        void menuItemSelected (int, int) override {}

        void openFile (const juce::File&);
        /** Abre un archivo de audio o un proyecto .sclp (linea de comandos / doble clic). */
        void openAny (const juce::File&);
        bool isInterestedInFileDrag (const juce::StringArray&) override;
        void filesDropped (const juce::StringArray&, int, int) override;
        /** Pregunta si hay cambios sin guardar y luego ejecuta 'then'. */
        void confirmDiscard (std::function<void()> then);

        std::function<void (const juce::String&)> onTitleChanged;

    private:
        juce::ApplicationCommandManager& commands;
        juce::AudioFormatManager formatManager;
        AudioEngine engine;
        WaveDocument doc;
        std::unique_ptr<juce::ApplicationProperties> props;

        juce::MenuBarComponent menuBar;
        juce::TextButton waveModeBtn { "Onda" }, multiModeBtn { "Multipista" }, createModeBtn { "Crear" }, spectralBtn { "Espectral" },
                         coloursBtn { "COLORES" }, waveViewBtn { "Onda" }, specViewBtn { "Espectral" },
                         undoBtn { juce::CharPointer_UTF8 ("\xe2\x86\xb6 Deshacer") }, redoBtn { juce::CharPointer_UTF8 ("\xe2\x86\xb7 Rehacer") };
        WaveformView waveView;
        Session session;
        std::unique_ptr<MultitrackView> multiView;
        TransportBar transport;
        LevelMeter meter;
        StatusBar status;
        juce::TooltipWindow tooltips { this, 600 };
        std::unique_ptr<juce::FileChooser> chooser;

        bool multitrackMode = false;
        bool loopMode = false;
        juce::int64 pausedAt = -1;

        // Portapapeles interno
        juce::AudioBuffer<float> clipboard;
        double clipboardRate = 44100.0;
        bool clipboardIsClip = false;   // lo ultimo copiado fue un clip del multipista (si no, audio)
        juce::String clipboardName { "Audio copiado" };

        void setMultitrackMode (bool);
        // ---- navegacion del estudio: Crear (produccion), Multipista (grabacion), Onda (edicion), Xtraker (stems)
        StudioNav nav;
        std::vector<int> navHistory;
        bool navigatingBack = false;
        int currentSection() const;
        void setSection (int section);
        void goBackSection();
        void noteSectionChange (int previous);
        void hideXtrakerSection();
        std::unique_ptr<asr10::Asr10Host> asrHost;          // sala XS-10 (emulador con las EPROM del usuario)
        std::unique_ptr<asr10::Asr10Studio> asrRoom;
        static inline std::atomic<MachineTake*> takeLink { nullptr };      // la toma de las maquinas hacia el multipista
        MachineTake take; int takesSaving = 0; AuxSource* takeAux = nullptr;
        std::vector<MachineTake::Source> takeSources (int mode) const; juce::String startTake (int mode); void finishTake(); juce::File closeTake(); void keepTake(); void discardTake();
        // ---- exportar la cancion o secuencia de la maquina: la toca entera, la graba y la lleva al multipista o a la Playlist de Crear
        enum { toMulti = 1, toCreate = 2 };
        struct SongInfo { juce::String name; double pad = 0, length = 0, bpm = 0; int bars = 0, beats = 4; };      // pad: silencio hasta la primera nota; length: duracion exacta (0: tal cual)
        struct SongExport; std::unique_ptr<juce::Timer> songExport; juce::String exportText; juce::uint32 exportTextUntil = 0;
        void exportMenu (juce::Component& button); void exportSong (int where, bool perTrack); void exportCut(); bool exporting() const; void sendTakes (juce::Array<juce::File>, int where, bool perTrack, SongInfo, bool keepName = false);
        bool masterPosition (int machine, double& beat, double& bpm, int& beats, juce::String& shown); juce::String mpcLine (int l) const;
        static bool passToTape (const juce::AudioBuffer<float>& machine, juce::AudioBuffer<float>& out, int n, double rate);
        struct Studio; static inline std::atomic<Studio*> studioLink { nullptr };
        static bool studioTakes (int index, juce::AudioBuffer<float>& out, int n, double rate);      // el estudio MIDI hace sonar a todas a la vez
        static bool studioInput (int index, const float* const* in, int channels); static void studioLive (const juce::MidiMessage&);
        struct AsrAux : AuxSource   // la salida del XS-10 se suma a la del dispositivo mientras la sala esta abierta
        {
            asr10::Asr10Host* host = nullptr;
            juce::AudioBuffer<float> tmp;
            void addTo (juce::AudioBuffer<float>& out, int numSamples, double deviceRate) override
            {
                if (studioTakes (0, out, numSamples, deviceRate)) return;
                if (host == nullptr || out.getNumChannels() < 1) return;
                if (tmp.getNumSamples() < numSamples) return;   // se prepara fuera del hilo de audio
                host->renderAudio (tmp.getWritePointer (0), tmp.getWritePointer (1), numSamples, deviceRate);
                if (auto* k = takeLink.load()) { juce::AudioBuffer<float> v (tmp.getArrayOfWritePointers(), 2, numSamples); k->push (v, nullptr, numSamples); }
                if (passToTape (tmp, out, numSamples, deviceRate)) return;
                out.addFrom (0, 0, tmp, 0, 0, numSamples);
                out.addFrom (out.getNumChannels() > 1 ? 1 : 0, 0, tmp, 1, 0, numSamples);
            }
            // las entradas 1-2 de la interfaz de audio son la entrada de sampleo del XS-10
            void takeInput (const float* const* inputs, int numInputs, int numSamples, double deviceRate) override
            {
                if (studioInput (0, inputs, numInputs)) return;
                if (host == nullptr || numInputs < 1 || inputs == nullptr || inputs[0] == nullptr) return;
                const float* r = numInputs > 1 && inputs[1] != nullptr ? inputs[1] : inputs[0];
                host->feedInput (inputs[0], r, numSamples, deviceRate);
            }
        };
        AsrAux asrAux;
        struct AsrMidi : juce::MidiInputCallback
        {
            // reparte el MIDI de los controladores: con la sala XS-10 abierta va SOLO al XS-10 (si no, el
            // MPK mini tocaria a la vez los pads/instrumento de Crear o el VSTi del rack, sonidos superpuestos)
            std::atomic<asr10::Asr10Host*> host { nullptr };
            std::atomic<juce::MidiMessageCollector*> rack { nullptr }, seq { nullptr }, xs12 { nullptr };
            MainComponent* mpkOwner = nullptr;
            void handleIncomingMidiMessage (juce::MidiInput* src, const juce::MidiMessage& arrived) override
            {
                auto m = arrived; if (auto* o = mpkOwner; o != nullptr) { if (o->mpkSeen (m) || o->mpkTake (m)) return; }
                studioLive (m);
                if (auto* h = host.load()) { h->midiFromHost (m); return; }
                if (auto* x = xs12.load()) { x->addMessageToQueue (m); return; }
                if (auto* r = rack.load()) r->handleIncomingMidiMessage (src, m);
                if (auto* q = seq.load()) q->handleIncomingMidiMessage (src, m);
            }
        };
        AsrMidi asrMidi;
        AuxSource* auxBeforeAsr = nullptr;
        void showAsr();
        bool asrVisible() const;
        // ---- sala XS-12 Turbo ----
        struct Xs12Room
        {
            Sp12Processor proc;
            juce::MidiMessageCollector midi;
            std::unique_ptr<juce::Component> backdrop;
            std::unique_ptr<juce::AudioProcessorEditor> editor;
        };
        std::unique_ptr<Xs12Room> xs12;
        struct Xs12Aux : AuxSource
        {
            juce::AudioProcessor* proc = nullptr;
            juce::MidiMessageCollector* midiIn = nullptr;
            juce::AudioBuffer<float> tmp;
            juce::MidiBuffer midi;
            double preparedRate = 0.0;
            int index = -1; bool samplesIn = true;                      // su pestana, para el estudio MIDI
            Xs12Aux (int i = -1) : index (i) {}
            void addTo (juce::AudioBuffer<float>& out, int numSamples, double deviceRate) override;
            void takeInput (const float* const* in, int channels, int, double) override { studioInput (index, in, channels); }
            void render (juce::MidiBuffer& m, const juce::AudioBuffer<float>* input, int n, double deviceRate);      // deja el sonido en tmp y su MIDI OUT en m
        };
        Xs12Aux xs12Aux { 1 };
        // ---- MAQUINAS DE ESTUDIO: XS-10, XS-12 Turbo y MPC3000 en una sola area con pestanas ----
        struct MachineTabs;
        std::unique_ptr<MachineTabs> machineTabs;
        int lastMachine = 0;                       // 0 XS-10, 1 XS-12, 2 MPC3000
        void showMachine (int m);
        int visibleMachine() const;                // -1 si ninguna
        void ensureMachineTabs();
        struct MpcRoom
        {
            std::unique_ptr<juce::AudioPluginInstance> plugin;
            std::unique_ptr<juce::AudioProcessorEditor> editor;
            juce::MidiMessageCollector midi;
            std::unique_ptr<juce::Component> backdrop;
            juce::String error;
        };
        std::unique_ptr<MpcRoom> mpc;
        Xs12Aux mpcAux { 2 };
        float mpcAspect = 0.0f;
        void showMpc();
        void riddimMenu(); void playSamplerRiddim (int machine, int index, bool kit = false); void restoreMpcDisk(); void mpcRiddim (const File& disk); void openMpcRiddim(); bool riddimLoading = false; struct RiddimJob; std::shared_ptr<RiddimJob> riddimJob;      // riddims en la ASR, la SP-12 y la MPC3000
        bool mpcVisible() const;
        void hideMpc();
        void loadMpcPlugin (const juce::File& vst3);
        static juce::File findMpcVst3();
        void layoutMpc (juce::Rectangle<int> area);
        void hideAsrRoom();
        struct Xs81Room
        {
            Xs81Processor proc;
            juce::MidiMessageCollector midi;
            std::unique_ptr<juce::Component> backdrop;
            std::unique_ptr<juce::AudioProcessorEditor> editor;
        };
        std::unique_ptr<Xs81Room> xs81;
        Xs12Aux xs81Aux { 3 };
        void showXs81();
        bool xs81Visible() const;
        void hideXs81();
        void layoutXs81 (juce::Rectangle<int> main);
        struct Xs50Room
        {
            Xs50Processor proc;
            juce::MidiMessageCollector midi;
            std::unique_ptr<juce::Component> backdrop;
            std::unique_ptr<juce::AudioProcessorEditor> editor;
        };
        std::unique_ptr<Xs50Room> xs50;
        Xs12Aux xs50Aux { 4 };
        void showXs50();
        bool xs50Visible() const;
        void hideXs50();
        void layoutXs50 (juce::Rectangle<int> main);
        struct Xs01Room
        {
            Xs01Processor proc;
            juce::MidiMessageCollector midi;
            std::unique_ptr<juce::Component> backdrop;
            std::unique_ptr<juce::AudioProcessorEditor> editor;
        };
        std::unique_ptr<Xs01Room> xs01;
        Xs12Aux xs01Aux { 5 };
        void showXs01();
        bool xs01Visible() const;
        void hideXs01();
        void layoutXs01 (juce::Rectangle<int> main);
        struct KingRoom
        {
            KingstonProcessor proc;
            juce::MidiMessageCollector midi;
            std::unique_ptr<juce::Component> backdrop;
            std::unique_ptr<juce::AudioProcessorEditor> editor;
        };
        std::unique_ptr<KingRoom> king;
        Xs12Aux kingAux { 6 };
        void showKing();
        bool kingVisible() const;
        void hideKing();
        void layoutKing (juce::Rectangle<int> main);
        // M1, TR-707, HR-16, MPC60, PROTEUS, U-110, DX100, PLANET PHATT, TRITON, EMULATOR III y II: de la pestana 7 en adelante, cada una con su sistema original (RomStudio)
        struct RomRoom
        {
            std::unique_ptr<RomProcessor> proc;
            juce::MidiMessageCollector midi;
            std::unique_ptr<juce::Component> backdrop;
            std::unique_ptr<juce::AudioProcessorEditor> editor;
            Xs12Aux aux;
        };
        static constexpr int kTape = 7 + romwaves::kMachines, kDesk = kTape + 1;      // pestanas de la B-16 y de la consola: detras de todas las maquinas
        std::array<std::unique_ptr<RomRoom>, romwaves::kMachines> roms;
        void showRom (int m);
        int romVisible() const;                    // -1 si ninguna
        void hideRoms();
        void layoutRoms (juce::Rectangle<int> main);
        void closeRoms();
        // ---- B-16 (cinta de 16 pistas) y CONSOLA 1604: pestanas 14 y 15. Dos maquinas distintas unidas por su cable; se pueden ver por separado o juntas.
        // Con 'linked' cualquier otra maquina entra por los canales de la consola y se puede grabar en la cinta.
        struct TapeRoom : AuxSource
        {
            std::shared_ptr<xstudio::CableData> cable { std::make_shared<xstudio::CableData>() };
            B16Processor proc { true, cable };
            MixerProcessor desk { true, cable };
            std::unique_ptr<juce::Component> backdrop, editor, deskEditor;
            bool both = true;                      // juntas en la misma pantalla, con sus cables
            void start (double rate, int n);
            juce::AudioBuffer<float> tmp { 2, 16384 }, sums { 16, 16384 };
            juce::MidiBuffer midi;
            double preparedRate = 0.0;
            std::atomic<bool> linked { false }, separate { false };
            std::atomic<int> first { 0 };
            // la maquina que estaba abierta sigue sonando (por la consola) mientras se miran la B-16 o la consola
            juce::SpinLock feedLock;
            AuxSource* feeder = nullptr;
            int feederIndex = -1;
            void feed (AuxSource* s, int index) { const juce::SpinLock::ScopedLockType l (feedLock); feeder = s; feederIndex = index; }
            // microfono o linea de la tarjeta en los canales 1, 2...: cerrado mientras no se pida (si no, entra ruido y acople)
            std::atomic<bool> mic { false };
            std::atomic<int> used { 0 };              // canales que ocupa la maquina
            void openMic (bool);
            const float* const* micIn = nullptr;      // solo valen dentro del mismo bloque de audio
            int micChannels = 0, preparedBlock = 0;
            bool passed = false;
            void run (juce::AudioBuffer<float>& out, int n, double rate);
            void takeInput (const float* const* inputs, int numInputs, int numSamples, double deviceRate) override;
            void addTo (juce::AudioBuffer<float>& out, int numSamples, double deviceRate) override;
            // la salida de otra maquina: por la consola en vez de directa. false = que suene como siempre
            bool pass (const juce::AudioBuffer<float>& machine, juce::AudioProcessor* p, juce::AudioBuffer<float>& out, int n, double rate, const juce::AudioBuffer<float>* const* extra = nullptr, const float* gains = nullptr, int extras = 0);
            juce::AudioBuffer<float> pairs { 16, 16384 };      // las otras maquinas del estudio, un par de canales cada una
        };
        static inline std::atomic<TapeRoom*> tapeLink { nullptr };
        std::unique_ptr<TapeRoom> tape;
        struct TapeBar;
        std::unique_ptr<juce::Component> tapeBar;
        TapeRoom& tapeRoom();                      // la crea la primera vez
        // la maquina a toda la pantalla (F11, ESC para salir)
        void setBig (bool) override;
        bool isBig() const override { return big; }
        bool keyPressed (const juce::KeyPress&) override;
        void setLoupe (bool) override;
        bool hasLoupe() const override { return loupe.on(); }
        xstudio::Loupe loupe;
        bool big = false;
        void layoutBig();
        juce::Component* machineRoom() const; juce::Component* roomOf (int machine) const;
        juce::TextButton bigExit { "SALIR (ESC)" };
        void showTape (bool console, bool both = true);
        bool tapeVisible() const;
        void hideTape();
        void layoutTape (juce::Rectangle<int> main);
        void closeTape();
        void sessionToTape();
        void tapeSelfTest();                       // prueba: la caja XS-81 grabada por canales, sin tarjeta de sonido
        void showMultitrackForTape();
        int feedingMachine() const;                // la que suena: la visible o, en la B-16 y la consola, la que se quedo conectada
        juce::AudioProcessor* machineProcessor() const;   // la maquina que se ve (nullptr: XS-10 o ninguna)
        static void openOutputs (juce::AudioProcessor&);
        // ---- ESTUDIO MIDI (MainComponentStudio.cpp): una maquina lleva el secuenciador y las demas suenan a la vez conectadas a ella
        struct Studio
        {
            static constexpr int N = kTape;
            struct Slot { Xs12Aux* aux = nullptr; asr10::Asr10Host* host = nullptr; AsrAux* host_ = nullptr; std::atomic<bool> on { false }, release { false }; std::atomic<int> channel { 1 }; std::atomic<float> level { 0.8f }, peak { 0 }; std::atomic<int> hits { 0 }; juce::MidiBuffer in, fromMaster; std::array<bool, 128> held {}; double collectorRate = 0; };
            std::array<Slot, N> slots; juce::SpinLock lock;
            std::atomic<bool> active { false }, close { false }, machinesIn { true }, micIn { false }; std::atomic<int> master { 2 }, armed { -1 }, visible { -1 }, ask { 0 }, trackChannel { 0 };      // trackChannel: el canal de la pista activa de la que manda (0: sus propios sonidos). ask: canal de pista, o -1 - transporte
            juce::MidiMessageCollector keys; juce::MidiBuffer scratch; std::array<std::atomic<juce::uint32>, 128> liveAt; std::array<bool, 128> dropped {};
            juce::AudioBuffer<float> bus { 2, 16384 }, toSample { 2, 16384 }, silence { 2, 16384 }; int busLength = 0, hello = 0; double rate = 0; const float* const* mic = nullptr; int micChannels = 0;
            std::atomic<bool> wantLcd { false }, freshLcd { true }; juce::SpinLock lcdLock; std::array<juce::uint8, 2523> lcdData {}; std::atomic<juce::uint32> lcdSerial { 0 }; std::atomic<int> told { 0 }; std::array<int, 3> riddim { -1, -1, -1 };      // la pantalla que manda la MPC3000 (7 bits por byte), sus 8 lineas de texto y sus luces
            Studio(); bool process (int front, juce::AudioBuffer<float>& out, int n, double r); void render (Slot&, const juce::AudioBuffer<float>* input, int n, double r); void live (const juce::MidiMessage&); bool takeInput (int index, const float* const* in, int channels);
        };
        std::unique_ptr<Studio> studio_; struct StudioPanel; std::unique_ptr<juce::DocumentWindow> studioWindow; std::unique_ptr<juce::Timer> studioWatch;
        std::unique_ptr<xstudio::MpkInbox> mpk; std::unique_ptr<juce::Timer> mpkWatch; std::atomic<int> mpkMachine { -1 }; int mpkInstrument = -1; void startMpk(); bool mpkTake (juce::MidiMessage&); void mpkKnob (int, float); void mpkButton (int); void mpkProgram (int); void mpkBank (int); bool mpkSeen (juce::MidiMessage&); int mpkBankNow = 0, mpkBankOf = -1;
        // lo ultimo que mando el controlador, para verlo en la franja de teclas
        struct MpkLive { std::array<std::atomic<int>, 128> vel {}; std::atomic<int> note { -1 }, velocity { 0 }, channel { 1 }, knob { -1 }, value { 0 }, cc { -1 }; std::atomic<juce::uint32> count { 0 }; } mpkLive;
        struct NoteStrip; std::unique_ptr<juce::Component> noteStrip; int stripH() const; static const char* const* knobNames (int machine); void mpkWindow(); std::unique_ptr<juce::DocumentWindow> mpkDialog; void machineTransport (int machine, int what); void mpkSelfTest();
        struct AsrSetter; std::shared_ptr<AsrSetter> asrSetter; std::array<int, 17> asrTracks {}; std::atomic<bool> asrReady { false }; juce::CriticalSection studioTextLock; juce::String studioText;
        Studio& studio(); void saveStudio(); void studioConnect(); bool studioHas (int) const; void studioWake (int); void studioTurn (bool); void studioMachine (int, bool on); juce::String studioRecordOn (int); juce::String asrMidiTrack (int channel, const juce::String& name); void studioTransport (int what); void showStudio(); void studioRecord (int where); bool studioRecording (int where) const; juce::String studioTakeText() const; int studioTakes() const; void studioDesk(); bool studioDeskOn() const; void closeStudio(); void studioSelfTest(); void studioTrack();
        void showXs12();
        bool xs12Visible() const;
        void hideXs12();
        // Onda -> maquinas (MainComponentMachines.cpp): 0 XS-10, 1 MPC3000, 2 XS-12 (pad 0-7 o -1)
        void saveSoundForMachine (int machine, int pad);
        void addMachineSaveMenu (juce::PopupMenu& m);
        static juce::File machineSoundsFolder (const juce::String& machine);
        void layoutXs12 (juce::Rectangle<int> main);
        std::unique_ptr<juce::Component> xtrakerOwner;   // XTRAKER como sala de la app (no como ventana)
        std::map<juce::String, std::shared_ptr<PluginRack>> stemRacks;   // inserts VST / nativos de cada stem de XTRAKER
        /** XTRAKER dentro de la app (una sola ventana interna). */
        void showXtraker (const juce::File& file = {}, bool clone = false);
        /** Descargar audio de un enlace (AudioConverter integrado) y abrirlo en la Onda. */
        void showLinkDownloader();
        juce::Component::SafePointer<juce::Component> xtrakerWindow;
        void setCreateMode (bool);
        bool createMode = false;
        std::unique_ptr<CreateView> createView;
        std::unique_ptr<juce::Timer> autosaveTimer;
        std::unique_ptr<juce::Timer> asrMidiTimer;   // sala XS-10: activa las entradas MIDI (y las que se enchufen despues)
        void enableAllMidiInputs();   // copia automatica del proyecto de Crear en Proyectos\Autoguardado
        int beatEdits = 0, beatEditsSaved = 0;
        void autosaveBeat();
        std::unique_ptr<rtui::RackConsoleManager> rackConsole;   // consola RETRACKER como mezclador del rack (opcional)
        std::unique_ptr<rtui::RackConsoleManager> mtConsole;     // ... y de las pistas del Multipista
        std::unique_ptr<rtui::RackConsoleManager> waveConsole;   // ... y de la Onda (un canal estereo)
        /** La Onda pasa por la consola (y por el rack de la onda si monitorea) en la salida del motor. */
        struct WaveOutput : public TrackInsertProcessor
        {
            std::atomic<TrackInsertProcessor*> rack { nullptr };
            std::atomic<rtc::Console*> console { nullptr };
            juce::SpinLock lock;
            juce::AudioBuffer<float> tmp;
            void prepare (double sr, int bs) override { tmp.setSize (2, juce::jmax (bs, 4096)); if (auto* r = rack.load()) r->prepare (sr, bs); }
            bool isEmpty() const override { auto* r = rack.load(); return (r == nullptr || r->isEmpty()) && console.load() == nullptr; }
            void process (juce::AudioBuffer<float>& b, int n) override
            {
                if (auto* r = rack.load()) if (! r->isEmpty()) r->process (b, n);
                const juce::SpinLock::ScopedTryLockType sl (lock);
                auto* c = console.load();
                if (! sl.isLocked() || c == nullptr || n > tmp.getNumSamples()) return;
                const float* inL[1] = { b.getReadPointer (0) };
                const float* inR[1] = { b.getReadPointer (b.getNumChannels() > 1 ? 1 : 0) };
                bool mono[1] = { b.getNumChannels() < 2 };
                c->process (inL, inR, mono, n, tmp.getWritePointer (0), tmp.getWritePointer (1));
                for (int ch = 0; ch < juce::jmin (2, b.getNumChannels()); ++ch) b.copyFrom (ch, 0, tmp, ch, 0, n);
            }
        } waveOut;
        void updateWaveOutput();
        /** Mesa de mezcla de cada sala (0 simple, 1 RETRACKER analogica, 2 RT-16D digital). */
        juce::TextButton deskBtn { "MESA" };
        int deskModeFor (int section) const;
        void setDeskMode (int section, int mode);
        void showDeskMenu();
        void openDeskWindow();
        void refreshDeskButton();
        juce::AudioBuffer<float> renderSequence (int loops);
        void addVstiChannel (int replaceChannel = -1);
        void placeVsti (const juce::PluginDescription&, int replaceChannel);
        void exportChannelsToMultitrack (bool splitPads);
        void exportPlaylistTracksToMultitrack();
        // Edicion de la muestra de un pad en la vista de Onda
        int padInWave = -1, channelInWave = -1;
        void editChannelInWave (int channel);
        std::array<juce::uint32, 5> ctrlPressSeen {};
        juce::uint32 ctrlProgramSeen = 0;
        juce::TextButton padReturnBtn { "Devolver al pad y volver a Crear" }, padCancelBtn { "Cancelar" };
        void editPadInWave (int pad);
        void returnPadFromWave (bool apply);
        void sendWaveToPad();
        /** Integracion entre partes: la seleccion de la onda (o el portapapeles) va al multipista, al rack o a un archivo. */
        juce::AudioBuffer<float> waveSelectionOrAll (bool& wasSelection);
        void saveWaveSelectionAs();
        void sendAudioToMultitrack (juce::AudioBuffer<float>, double rate, const juce::String& name);
        void sendAudioToRack (juce::AudioBuffer<float>, double rate, const juce::String& name);
        void showSendSelectionMenu();
        void pollControllerButtons();
        // Efectos por canal de la vista Crear (0 = pads, 1..63 canales, 64 = salida maestra)
        std::array<std::unique_ptr<PluginRack>, 65> channelFxRacks;
        PluginRack* channelFxRack (int index, bool create);
        void applyFxSpec (int channel, const juce::String& spec);
        std::vector<seq::MixSuggestion> analyseRackMix();
        void showMixAssistant();
        struct MixUndo { int channel = 0; float vol = 1, pan = 0; bool hadRack = false; juce::String rack; };
        std::vector<MixUndo> mixUndo;
        void openChannelFx (int index);
        void syncFxTextFromRacks();
        void rebuildFxRacksFromText();
        void updateTitle();
        void updateStatus();
        void onTick();
        void changeListenerCallback (juce::ChangeBroadcaster*) override;

        // Archivo
        void doOpen();
        void doSaveAs();
        void saveTo (const juce::File&, int bitDepth);
        void addRecentFile (const juce::File&);

        // Transporte
        void doPlay (bool toEnd);
        void doStop();
        void doRecord();
        void finishRecording (const juce::Array<juce::File>&);

        // ---- Edicion / efectos / generadores (MainComponentEdit.cpp)
        LivePreview livePreview;
        bool previewActive = false;
        int lastEffectID = 0;

        void addEditCommands (juce::Array<juce::CommandID>&);
        bool getEditCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&);
        bool performEdit (juce::CommandID);
        void addEditMenuItems (int menuIndex, juce::PopupMenu&);

        ParamValues loadParams (const juce::String& key);
        void saveParams (const juce::String& key, const ParamValues&);
        void showEffect (int commandID);
        void applyEffect (const EffectDef&, const ParamValues&);
        using PreviewRender = std::function<void (juce::AudioBuffer<float>&, double, const ProgressFn&)>;
        void startPreview (PreviewRender render, bool fromSelection);
        void updatePreview (PreviewRender render);
        void stopPreview();
        PresetStore makePresetStore (const juce::String& key);
        void wirePreview (ParamDialog::Callbacks&, std::function<PreviewRender (const ParamValues&)> make, bool fromSelection,
                          std::function<bool()> canStart = nullptr);
        void quickProcess (const juce::String& name, std::function<void (juce::AudioBuffer<float>&)> fn);
        void insertGenerated (juce::AudioBuffer<float>&& data, const juce::String& name);
        void showNewDialog();
        void showMixPaste();
        void showGenerator (int commandID);
        void showConvertSampleType();
        void jumpMarker (bool next);
        void installNoiseProfileHook();

        // ---- Multipista (MainComponentMulti.cpp)
        std::optional<Clip> clipClipboard;
        std::vector<int> recordingTracks;
        double recordStartSec = 0.0;
        // ---- Pistas MIDI (MainComponentMidi.cpp)
        MidiRecorder midiRecorder;
        std::vector<int> midiRecordingTracks;   // uids
        bool midiRecording = false;
        void showAddMidiTrackMenu();
        void addMidiTrack (const juce::PluginDescription* instrument);
        void openMidiClipEditor (int clipId);
        bool startMidiRecording();
        void finishMidiRecording();
        int armedMidiTrack() const;
        double midiRecordAnchorMs = 0.0;

        void addMultiCommands (juce::Array<juce::CommandID>&);
        bool getMultiCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&);
        bool performMulti (juce::CommandID);
        juce::PopupMenu getMultiMenu();
        void showMixdown();
        void showExportStems();
        void exportCreateStems();
        void exportForDaw();
        /** Hace la exportacion para otro DAW en 'parent' (tambien la usan las pruebas). Devuelve la carpeta creada. */
        juce::File exportForDawTo (const juce::File& parent, bool splitPads, juce::String& report);
        void showBusMixer();
        void doInsertAudio();
        void separateStemsToTracks (juce::AudioBuffer<float>&& data, double rate, const juce::String& name, double start);
        void newSession();
        void openSession();
        void saveSession (bool saveAs);
        void doPlayMulti (bool toEnd);
        void doRecordMulti();
        void finishMultiRecording (const juce::Array<juce::File>&);
        bool writeAudioFile (const juce::File&, const juce::AudioBuffer<float>&, double sampleRate, int formatIndex, juce::String& error);
        juce::File findLame();

        // ---- Secuenciador estilo MPC (Hito 7+)
        seq::SequencerEngine sequencer;

        // ---- Plugins VST3/VST2 (MainComponentPlugins.cpp)
        std::unique_ptr<PluginHost> pluginHost;
        std::unique_ptr<PluginRack> waveRack;
        bool waveMonitor = true;
        std::map<int, std::shared_ptr<PluginRack>> trackRacks; // por uid de pista
        double preparedRate = 0.0;
        int preparedBlock = 0;

        void initPlugins();
        void shutdownPlugins();
        void devicePrepared();
        void openTrackRack (int trackIndex);
        PluginRack* rackForKey (int key, const juce::String& name, bool create);
        void openRackKey (int key, const juce::String& name);
        juce::Component::SafePointer<juce::Component> mixerWindow;
        void openWaveRack();
        void applyWaveRack();
        void syncRackStates();
        void reconcileRacks();
        void updateMidiTarget();
        void launchWindow (juce::Component* content, const juce::String& title);

        void showAudioSettings();
        // ---- Audio/MIDI avanzado (tarjetas multicanal, TASCAM Model 12)
        AudioMidiOptions audioOpts;
        bool firstAudioRun = false;
        std::unique_ptr<juce::XmlElement> savedAudioXml;   // configuracion de la tarjeta guardada (se respeta aunque tarde en aparecer)
        bool audioChangedByUser = false;
        void saveAudioDeviceState();
        std::unique_ptr<ControlSurface> surface;
        std::unique_ptr<juce::MidiOutput> clockOut;
        juce::String openClockId;
        void applyAudioOptions();
        void updateMonitors();
        int recordCompensationSamples() const;
        void updateLiveRecordCompensation();
        void showAbout();
        void showShortcuts(); void showManual();

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
    };
}
