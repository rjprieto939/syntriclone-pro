#pragma once
#include "core/WaveDocument.h"
#include "seq/Instruments.h"
#include "seq/ControllerMap.h"
#include "seq/Groove.h"

namespace syntri::rtc { class Console; }

namespace syntri::seq
{
    /** Motor del secuenciador estilo MPC a 96 PPQ, exacto a la muestra.
        - Las notas se programan en la muestra exacta de su tick (sin acumulacion de error).
        - Timing Correct en la entrada (al grabar) y posterior; swing MPC 50-75 %.
        - Note Repeat sincronizado a la rejilla (momentaneo o enclavado).
        - Grabacion/overdub en bucle con cuenta previa, metronomo y borrado en vivo.
        - Entrada MIDI USB a traves de un mapa de controlador (preajuste Akai MPK mini). */
    class SequencerEngine : public PlaybackSource, public juce::ChangeBroadcaster, private juce::Timer
    {
    public:
        SequencerEngine();
        ~SequencerEngine() override;

        // ---- Configuracion (hilo de mensajes)
        void prepare (double deviceRate, int maxBlock);
        /** Mezclar el Channel Rack con la consola RETRACKER (nullptr = mezcla normal). La consola ya debe
            estar preparada a la frecuencia del dispositivo. Hilo de mensajes. */
        void setConsole (rtc::Console* c) { const juce::SpinLock::ScopedLockType sl (consoleLock); rackConsole = c; }
        juce::SpinLock& getConsoleLock() { return consoleLock; }
        double getDeviceRate() const { return deviceRate; }
        int getMaxBlock() const { return maxBlock; }
        void setEngineModel (EngineModel, bool linear60 = false);
        EngineSpec getEngineSpec() const { return spec; }
        PadSampler& getDrumSampler() { return *drums; }
        const PadSampler& getDrumSampler() const { return *drums; }
        int addInstrument (std::unique_ptr<Instrument>);
        /** Cambia el instrumento de un canal (1..n) conservando sus notas, volumen y paneo. */
        void replaceInstrument (int channel, std::unique_ptr<Instrument>);
        /** Anade al rack los instrumentos nativos (Bajo 303, FM DX100, Pluck) con un preset. */
        void addDefaultInstruments();
        /** Quita todos los canales salvo el sampler de pads y restaura el kit por defecto. */
        void resetInstruments();
        Instrument* getInstrument (int index) const;
        int getNumInstruments() const { return (int) channels.size(); }

        // ---- Secuencias (hilo de mensajes; los cambios se publican con commit())
        std::vector<Sequence>& edit() { return sequences; }
        const std::vector<Sequence>& getSequences() const { return sequences; }
        int getCurrentSequence() const { return current; }
        void setCurrentSequence (int i);
        Sequence& currentSequence() { return sequences[(size_t) current]; }
        /** Publica los cambios hechos a las secuencias al hilo de audio. */
        void commit();
        /** Garantiza una pista por canal (pista i = canal i, como el Channel Rack). */
        void ensureTracks();
        int nextNoteId() { return ++noteCounter; }

        // ---- Playlist / modo cancion
        Song& editSong() { return song; }
        const Song& getSong() const { return song; }
        std::atomic<bool> songMode { false };
        juce::int64 getPlayLength() const;
        int nextClipId() { return ++clipCounter; }

        // ---- Transporte
        void start (juce::int64 fromTick, bool record);
        void stop();
        bool isPlaying() const { return playing.load(); }
        bool isRecording() const { return recording.load(); }
        /** Se graban notas (en modo cancion REC solo graba automatizacion). */
        bool recordingNotes() const { return recording.load() && ! songMode.load(); }
        bool isCountingIn() const { return countingIn.load(); }
        juce::int64 getCurrentTick() const { return currentTick.load(); }
        /** Posicion dentro de la cancion o del patron (con los bucles ya aplicados). */
        juce::int64 getPosition() const { return juce::jmax ((juce::int64) 0, currentPos.load()); }
        /** Desde donde arranca PLAY: la zona de bucle o la marca de la regla en modo cancion; si no, el principio. */
        juce::int64 playStart() const { return ! songMode.load() || song.lengthTicks() <= 0 ? 0 : song.hasRegion() && song.loopStart < song.lengthBars() * ticksPerBar4_4 ? song.loopStart : playFrom < song.lengthTicks() ? playFrom : 0; }
        juce::int64 playFrom = 0;
        /** Al exportar: suena entera este numero de veces, sin la zona de bucle, y para (0 = reproduccion normal). */
        std::atomic<int> renderPasses { 0 };
        void setTempo (double bpm);
        double getTempo() const { return requestedTempo.load(); }

        // ---- Timing Correct / Note Repeat / grabacion
        TimingCorrect timingCorrect;            // se lee en el hilo de audio (escrituras atomicas por campo)
        /** Respuesta a la fuerza del golpe (pads y teclado USB): 0 sensible (lineal), 1 suave (los golpes flojos
            suenan mas), 2 dura (hay que pegar fuerte), 3 FULL LEVEL (todo a 127, como la MPC). Afecta a lo que
            suena y a lo que se graba. */
        std::atomic<int> velocityMode { 0 };
        static int shapeVelocity (int v, int mode)
        {
            if (v <= 0) return v;
            switch (mode)
            {
                case 1: return juce::jlimit (1, 127, (int) std::round (127.0 * std::pow (v / 127.0, 0.6)));
                case 2: return juce::jlimit (1, 127, (int) std::round (127.0 * std::pow (v / 127.0, 1.6)));
                case 3: return 127;
                default: return v;
            }
        }
        std::atomic<int> repeatDivision { (int) Division::q16 };
        std::atomic<bool> repeatFollowsTC { false };
        std::atomic<bool> noteRepeat { false };   // activo mientras se mantiene (o enclavado)
        std::atomic<bool> overdub { true };       // false = reemplazar lo grabado en el ciclo
        std::atomic<bool> metronome { true };
        /** El clic solo suena mientras se graba (y en la cuenta previa). */
        std::atomic<bool> metronomeRecordOnly { false };
        std::atomic<int> countInBars { 1 };
        std::atomic<bool> erase { false };        // mantener ERASE + pad borra ese pad al pasar
        std::atomic<int> recordTrack { 0 };
        std::atomic<int> selectedChannel { 0 };
        std::atomic<int> padBank { 0 };           // A-D
        enum class SixteenLevels { off = 0, velocity, tune, chromatic, chromaticLow };
        std::atomic<int> sixteenLevels { 0 };
        std::atomic<int> sixteenLevelsPad { 0 };
        /** Desplazamiento en semitonos de un nivel de 16 LEVELS (pad 0..15). */
        static int levelTune (int mode, int level)
        {
            if (mode == (int) SixteenLevels::tune) return level - 8;
            if (mode == (int) SixteenLevels::chromatic) return level;
            if (mode == (int) SixteenLevels::chromaticLow) return level - 12;
            return 0;
        }
        // ---- NOTE VARIATION (fader de la MPC 2000XL)
        enum class NoteVarMode { tune = 0, decay, attack, filter };
        std::atomic<int> noteVarMode { 0 };
        std::atomic<float> noteVar { 0.5f };   // 0..1 (centro = sin cambio)
        int noteVarTune() const { return noteVarMode.load() == 0 ? juce::roundToInt ((noteVar.load() - 0.5f) * 24.0f) : 0; }
        std::atomic<float> metronomeLevel { 0.5f };
        /** PAD MUTE (como la MPC): los pads mutean / desmutean en vez de sonar. */
        std::atomic<bool> padMuteMode { false };
        /** Cambia el mute de un pad (y de su grupo). Devuelve el nuevo estado. Cualquier hilo. */
        bool togglePadMute (int pad);
        /** Mutes de pads hechos durante la grabacion (pad, muteado, tick) para que la vista los grabe. */
        struct MuteEvent { int pad = 0; bool muted = false; juce::int64 tick = 0; };
        bool popMuteEvent (MuteEvent&);
        /** Ajusta la afinacion en vivo del pad activo segun el fader NOTE VARIATION. */
        void updateLiveTune();
        std::atomic<float> masterLevel { 0.8f };
        std::array<std::atomic<float>, 2> masterPeak {};      // picos de la salida, para la consola
        std::array<float, 1024> scope {};                       // ultimas muestras de la salida (solo para dibujar)
        std::atomic<int> scopePos { 0 };
        /** Salida de MIDI Clock (24 PPQN) + Start/Stop/SPP mientras suena el secuenciador. La crea y destruye la ventana principal. */
        std::atomic<juce::MidiOutput*> clockOutput { nullptr };
        std::atomic<double> clockLatencyMs { 0.0 };
        /** MIDI Learn del controlador: mientras learning = true, las notas/CC/pitch bend no suenan y
            el ultimo mensaje queda en learnedMsg (estado | dato1 << 8 | dato2 << 16) y learnCount aumenta. */
        std::atomic<bool> learning { false };
        std::atomic<juce::uint32> learnedMsg { 0 };
        std::atomic<int> learnCount { 0 };
        /** Compensacion de la grabacion en vivo (muestras): lo que tarda el audio en llegar a los oidos
            (latencia de salida + buffer). Las notas se graban donde el musico las oyo, no donde llegaron. */
        std::atomic<int> liveRecordCompSamples { 0 };
        /** MIDI en vivo sin el bloque extra de retardo del colector (se toca al inicio del bloque). */
        std::atomic<bool> liveLowLatency { true };
        /** Rango del pitch bend del teclado/joystick en semitonos. */
        std::atomic<int> bendRange { 2 };
        /** Render por separado (stems): solo suenan las notas de este canal / esta nota (-1 = todas). */
        std::atomic<int> renderOnlyChannel { -1 }, renderOnlyNote { -1 };
        /** Sincronia esclava: sigue el MIDI Clock de entrada (tempo, Start/Continue/Stop y SPP). */
        std::atomic<bool> extSync { false };
        /** Tempo medido del reloj externo (0 = sin reloj). */
        double getExternalTempo() const { return extTempo.load(); }
        bool isExternalClockPresent() const { return extClockSeen.load() > 0; }
        /** Se llama en el hilo de mensajes cuando el reloj externo pide arrancar (tick de inicio) o parar. */
        std::function<void (bool start, juce::int64 fromTick)> onExternalTransport;
        /** Atiende (en el hilo de mensajes) las peticiones del reloj externo; lo llama el temporizador (publico para las pruebas). */
        void serviceExternalSync();
        /** Mensaje de tiempo real (F8/FA/FB/FC/F2) en la muestra 'offset' del bloque siguiente (hilo de audio; publico para las pruebas). */
        void handleRealtime (const juce::uint8* raw, int size, int offset);
        // ---- Mezcla por canal (volumen 0..2 lineal, paneo -1..1); la automatizacion los sobrescribe
        static constexpr int maxChannels = 64;
        /** Carga de CPU (fraccion del tiempo real del bloque, suavizada) del secuenciador y de cada canal. */
        std::atomic<float> seqLoad { 0.0f };
        std::array<std::atomic<float>, maxChannels> channelLoad {};
        /** Biblioteca de grooves (fabrica + analizados) y groove de cada canal del rack (hilo de mensajes; despues commit()). */
        std::vector<Groove> grooves = factoryGrooves();
        std::array<GrooveSetting, maxChannels> channelGroove {};
        std::array<std::atomic<float>, maxChannels> channelVolume, channelPan;
        /** Transposicion del canal en semitonos (perilla PITCH de los ajustes del canal). */
        std::array<std::atomic<int>, maxChannels> channelPitch {};
        std::array<std::atomic<float>, maxChannels> channelPeak;
        std::array<std::atomic<float>, maxChannels> channelPeakRack {};   // medidores del Channel Rack (lector propio)
        /** Ultimo golpe en vivo (pad o teclado del controlador): para marcar el sonido en el rack y la MPC. */
        std::atomic<int> liveHitPad { -1 }, liveHitChannel { -1 }, liveHitCount { 0 };
        /** Mixer de la MPC: mute / solo y ecualizador de 3 bandas por canal (graves 100 Hz, medios
            con frecuencia ajustable, agudos 8 kHz; ganancias en dB, 0 = plano). */
        std::array<std::atomic<bool>, maxChannels> channelMute {}, channelSolo {};
        /** Color del canal en el rack (ARGB; 0 = color automatico). */
        std::array<juce::uint32, maxChannels> channelColour {};
        std::array<juce::uint32, 64> padColour {};   // color de cada pad en el rack y en los pads (0 = automatico)
        struct ChannelEq
        {
            std::atomic<float> lowDb { 0.0f }, midDb { 0.0f }, midHz { 1000.0f }, highDb { 0.0f };
            bool isFlat() const { return lowDb.load() == 0.0f && midDb.load() == 0.0f && highDb.load() == 0.0f; }
        };
        std::array<ChannelEq, maxChannels> channelEq;
        bool anySolo() const { for (auto& s : channelSolo) if (s.load()) return true; return false; }
        /** Valores aplicados en el ultimo bloque (para que la UI siga la automatizacion). */
        float getLiveVolume (int ch) const { return liveVol[(size_t) juce::jlimit (0, maxChannels - 1, ch)].load(); }
        float getLivePan (int ch) const { return livePan[(size_t) juce::jlimit (0, maxChannels - 1, ch)].load(); }
        /** Mientras el usuario mueve un control, su carril no se aplica (bit por canal: 1 vol, 2 pan, 4 parametros). */
        std::array<std::atomic<juce::uint8>, maxChannels> autoTouched;
        static float volFromNorm (float n) { return 2.0f * n * n; }
        static float normFromVol (float g) { return std::sqrt (juce::jlimit (0.0f, 2.0f, g) * 0.5f); }
        std::atomic<int> padChannel { 0 };

        // Arpegiador (teclado / piano) y correccion a escala en la entrada
        std::atomic<bool> arpOn { false }, arpLatch { false };
        /** Desplazamiento de octava del teclado MIDI (como los botones OCT del MPK mini). */
        std::atomic<int> keyOctave { 0 };
        std::atomic<int> arpMode { 0 }, arpOctaves { 1 }, arpDivision { (int) Division::q16 }, arpGate { 50 };
        std::atomic<bool> scaleLock { false };
        std::atomic<int> scaleRoot { 0 }, scaleIndex { 1 };       // canal que tocan los pads (0 = sampler de pads)

        // ---- Entrada
        void setControllerMap (const ControllerMap& m);
        ControllerMap getControllerMap() const;
        juce::MidiMessageCollector& getMidiCollector() { return midiIn; }
        /** Pads en pantalla / raton (velocidad 0 = soltar). */
        void padInput (int pad, int velocity);
        /** Escucha previa de un fragmento (chop, editor de muestras): suena una vez por la salida. */
        void previewAudio (std::shared_ptr<const juce::AudioBuffer<float>> data, double rate);
        void stopPreview() { previewAudio (nullptr, 44100.0); }
        /** Teclado en pantalla (velocidad 0 = soltar). */
        void keyInput (int note, int velocity);
        std::array<std::atomic<int>, 8> knobValues;
        std::atomic<juce::uint32> knobChanges { 0 };
        /** Botones del controlador (transporte y cambio de programa): contadores que la interfaz lee
            en su temporizador y ejecuta en el hilo de mensajes. */
        std::array<std::atomic<juce::uint32>, 5> transportPresses {};
        std::atomic<juce::uint32> programChanges { 0 };
        std::atomic<int> lastProgram { 0 };
        /** Cantidad del color sonoro de la maquina elegida (0..1). */
        std::atomic<float> engineColour { 1.0f };
        /** Pista de la mezcladora (multipista) de cada canal: 0 = automatica (una pista propia). */
        std::array<std::atomic<int>, 64> channelMixTrack {};
        /** Inserts de efectos (VST3 / nativos) por canal y en la salida maestra. Los posee la ventana
            principal; aqui solo el puntero (hilo de audio). fxText: estado para guardar el proyecto. */
        std::array<std::atomic<TrackInsertProcessor*>, 64> channelFx {};
        std::atomic<TrackInsertProcessor*> masterFx { nullptr };
        std::array<juce::String, 65> fxText;   // 0..63 canales, 64 = maestro
        std::array<std::atomic<int>, 64> padActivity; // para iluminar pads (velocidad del ultimo golpe)
        std::array<std::atomic<int>, 64> padHits {};  // golpes por pad (medidores del mixer)
        std::atomic<juce::uint32> midiActivity { 0 };

        // ---- Utilidades
        /** Aplica Timing Correct a las notas ya grabadas de una pista (todas si track < 0). */
        void quantizeExisting (int track);
        /** Cuantizacion detallada (ventana de cuantizar): rejilla, fuerza, swing, ventana de captura,
            inicios y/o finales, y opcionalmente solo una nota (p. ej. solo el charles). Devuelve las notas movidas. */
        struct QuantizeOptions
        {
            Division division = Division::q16;
            int strength = 100;      // 0..100 %
            int swing = 50;          // 50..75
            int window = 100;        // 1..100 %: solo se mueven las notas a menos de este % de media rejilla
            bool starts = true, ends = false;
            int onlyNote = -1;       // -1 = todas
            int shiftTicks = 0;
        };
        int quantizeNotes (int track, const QuantizeOptions&);
        /** Calibracion de la latencia de grabacion: desviacion media (ms) de los golpes respecto a los tiempos del metronomo. */
        std::atomic<bool> calibrating { false };
        std::array<std::atomic<float>, 32> calibOffsetsMs {};
        std::atomic<int> calibCount { 0 };
        bool exportMidi (const juce::File&, juce::String& error) const;
        /** Procesa la cola de grabacion (normalmente por temporizador). */
        void mergeRecorded();

        // PlaybackSource
        double getSourceSampleRate() const override { return deviceRate; }
        juce::int64 getSourceLength() const override { return (juce::int64) 1 << 40; }
        void renderBlock (juce::AudioBuffer<float>& dest, int numSamples, juce::int64 startSample) override;
        void renderIdle (juce::AudioBuffer<float>& dest, int numSamples) override;

        // Mapa de pista -> programa para pruebas/UI
        static juce::int64 barTicks (const Sequence& s) { return (juce::int64) s.beatsPerBar * PPQ; }

    private:
        struct NoteRef { int track, noteId, note, velocity, length, program, tune; float frac = 0.0f; int skip = 0; }; // frac: fraccion de tick (groove)
        struct PlayIndex
        {
            juce::int64 length = 384;
            juce::int64 from = 0, to = 384;          // zona que se repite
            bool loop = true, song = false;
            std::vector<std::pair<juce::int64, NoteRef>> audio; // notas largas de canales de audio: si se entra a mitad, suenan desde ese punto
            int beatsPerBar = 4;
            std::vector<std::vector<NoteRef>> byTick;
            std::vector<bool> trackAudible;
            struct Auto { SeqAutomation lane; juce::int64 offset = 0, regionStart = 0, regionEnd = 0; int kind = 0, index = -1; };
            std::vector<Auto> autos; // kind: 0 vol, 1 pan, 2 parametro nativo, 3 parametro VSTi
        };
        struct Event { int offset; int type; int channel; int note; int velocity; int tune; double skip = 0; };
        std::vector<std::pair<juce::int64, Event>> lateEvents;
        std::array<juce::int64, maxChannels> chanTicks {};
        struct Biquad { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; float z1[2] {}, z2[2] {}; };
        struct EqState { Biquad band[3]; float lastLow = 99, lastMid = 99, lastHz = 0, lastHigh = 99; };
        std::array<EqState, maxChannels> eqState;
        void processEq (int channel, juce::AudioBuffer<float>&, int start, int n);
        std::array<bool, maxChannels> chanAwake {}; // notas con groove que caen en el bloque siguiente
        enum { evOn = 0, evOff = 1, evClick = 2 };
        struct PendingOff { juce::int64 tick; int channel; int note; };
        struct RecEvent { int type; int track; Note note; }; // 0 = agregar, 1 = borrar (note.id)
        struct HeldNote { int track = 0; bool active = false; juce::int64 absTick = 0; juce::int64 pos = 0; int velocity = 0; int tune = 0; int note = 0; };

        std::vector<Sequence> sequences;
        Song song;
        int clipCounter = 0;
        int current = 0;
        int noteCounter = 0;
        std::vector<std::unique_ptr<Instrument>> channels;
        juce::CriticalSection channelsLock; // el hilo de audio solo lo intenta (nunca espera)
        PadSampler* drums = nullptr;
        EngineSpec spec = getSpec (EngineModel::model60);
        OutputStage outputStage;
        double deviceRate = 44100.0;
        int maxBlock = 4096;

        std::shared_ptr<const PlayIndex> published, audioIndex;
        juce::SpinLock publishLock;
        std::array<juce::int8, 128> keyShiftHeld {};
        bool sustainDown = false;
        std::array<bool, 128> sustainedKeys {};
        std::array<std::atomic<float>, maxChannels> liveVol, livePan;
        std::array<float, maxChannels> lastChanGain {};
        juce::AudioBuffer<float> chanBuf;
        juce::MidiBuffer clockBuf;
        bool clockRunning = false;
        void applyAutomation (const PlayIndex&, juce::int64 tick);
        const GrooveSetting* grooveFor (int program, int clipGroove, float clipAmount) const;
        void placeNote (PlayIndex&, juce::int64 base, const Note&, int track, int noteId, int program, const GrooveSetting*) const;
        void addAutos (PlayIndex&, const std::vector<SeqAutomation>&, int channelFilter, juce::int64 offset, juce::int64 regionStart, juce::int64 regionEnd) const; // octava aplicada a cada tecla pulsada (hilo de audio)
        mutable juce::SpinLock mapLock;
        ControllerMap controllerMap = ControllerMap::mpkMini();
        ControllerMap audioMap = ControllerMap::mpkMini();

        Clock clock, idleClock;
        std::atomic<bool> playing { false }, recording { false }, countingIn { false }, pendingStart { false }, stopRequested { false };
        std::atomic<juce::int64> startTick { 0 }, currentTick { 0 }, currentPos { 0 };
        juce::int64 posShift = 0;          // hilo de audio: posicion = tick + posShift
        bool enterAt = false;              // hilo de audio: se acaba de entrar en una posicion (arranque o salto del bucle)
        juce::int64 posAt (juce::int64 tick, const PlayIndex*) const;
        std::atomic<double> requestedTempo { 90.0 };
        double audioTempo = 90.0;

        // ---- MIDI Clock de entrada (hilo de audio)
        juce::int64 extSamplePos = 0, extLastClock = -1;
        std::array<double, 24> extIntervals {};
        int extNumIntervals = 0, extIntervalWrite = 0;
        std::atomic<double> extTempo { 0.0 };
        std::atomic<juce::int64> extSppTicks { 0 }, extClocks { 0 };
        std::atomic<bool> extRunning { false }, extStartReq { false }, extStopReq { false };
        std::atomic<int> extClockSeen { 0 };
        double lastAppliedExtTempo = 0.0;

        juce::MidiMessageCollector midiIn;
        juce::MidiBuffer midiBlock;
        juce::AbstractFifo uiFifo { 512 };
        juce::SpinLock previewLock;
        std::shared_ptr<const juce::AudioBuffer<float>> previewData, previewPlaying;
        double previewRate = 44100.0, previewPos = 0.0;
        bool previewNew = false;
        std::array<std::pair<int, int>, 512> uiEvents {}; // (codigo, velocidad): codigo >= 0 pad, < 0 tecla -(n+1)

        juce::AbstractFifo recFifo { 4096 };
        std::array<RecEvent, 4096> recEvents {};
        juce::AbstractFifo muteFifo { 256 };
        std::array<MuteEvent, 256> muteEvents {};

        std::vector<Event> events;
        std::array<PendingOff, 512> offs {};
        int numOffs = 0;
        std::array<int, 64> heldPadVel {};
        std::array<HeldNote, 192> heldNotes {}; // 64 pads + 128 teclas
        juce::AudioBuffer<float> mix;
        // consola analogica RETRACKER como mezclador del Channel Rack (opcional)
        std::atomic<rtc::Console*> rackConsole { nullptr };
        juce::SpinLock consoleLock;
        juce::AudioBuffer<float> conIn, conOut;
        std::array<bool, maxChannels> conActive {};

        // Arpegiador (hilo de audio)
        std::vector<int> arpHeld;
        int arpPressed = 0, arpCounter = 0, arpVelocity = 100;
        juce::Random arpRng;

        // Metronomo
        float clickPhase = 0, clickEnv = 0, clickFreq = 1000;

        void process (juce::AudioBuffer<float>& dest, int n, bool songRunning);
        void gatherInput (int n, juce::int64 blockStartSample, bool songRunning);
        void handleNote (bool isPad, int code, int velocity, int offset, juce::int64 blockStartSample, bool songRunning, int recOffset = 0x7fffffff);
        void pushRecord (const RecEvent&);
        void scheduleOff (juce::int64 tick, int channel, int note);
        int programForPads() const { return juce::jlimit (0, (int) channels.size() - 1, padChannel.load()); }
        void timerCallback() override;
        std::shared_ptr<const PlayIndex> buildIndex() const;
    };
}
