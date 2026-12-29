#pragma once
#include "core/Session.h"
#include "ui/Theme.h"

namespace syntri
{
    class MultitrackView;

    /** Cabecera de pista: nombre, M/S/R, volumen, paneo, salida, entrada, rack FX y medidor. */
    class TrackHeader : public juce::Component
    {
    public:
        TrackHeader (MultitrackView& owner, int index);
        void refresh (const Track& t, int numBuses, int numInputs);
        void resized() override;
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void setPeak (float p) { if (p > peak) peak = p; }
        void decayPeak();

        int index;

    private:
        MultitrackView& owner;
        juce::Label name;
        juce::TextButton muteBtn { "M" }, soloBtn { "S" }, armBtn { "R" }, fxBtn { "FX" };
        juce::Slider vol { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox },
                     pan { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        juce::ComboBox output, input;
        float peak = 0.0f, shownPeak = 0.0f;
        int lastBuses = -1, lastInputs = -1;
        juce::String lastInputNames;
        bool selected = false, isMidi = false;
    };

    /** Vista multipista: pistas, clips arrastrables, envolventes de volumen/paneo con nodos. */
    class MultitrackView : public juce::Component,
                           public juce::FileDragAndDropTarget,
                           private juce::ChangeListener,
                           private juce::Timer,
                           private juce::ScrollBar::Listener
    {
    public:
        MultitrackView (Session&, juce::AudioFormatManager&, juce::ApplicationCommandManager&);
        ~MultitrackView() override;

        std::function<bool()> isPlaying;
        /** Toma en curso de las maquinas: pinta su onda en la pista t (r = carril; x0 = su inicio en pantalla). */
        std::function<double (juce::Graphics*, int track, juce::Rectangle<int> lane, double pixelsPerSecond)> liveTake;
        std::function<juce::int64()> getPlayPosition;   // muestras a la frecuencia de la sesion
        std::function<void (int track)> onOpenRack;
        std::function<int()> getNumInputs;
        std::function<juce::StringArray()> getInputNames;   // nombres de las entradas activas del dispositivo
        std::function<void (const juce::String&)> onError;
        /** Parametros automatizables de los inserts de una pista: (destino "fx:r:p", nombre). */
        std::function<std::vector<std::pair<juce::String, juce::String>> (int track)> getFxTargets;
        /** Pistas MIDI: crear una (elegir instrumento), abrir el piano roll de un clip, Timing Correct del motor. */
        std::function<void()> onAddMidiTrack;
        std::function<void (int clipId)> onEditMidiClip;
        std::function<seq::TimingCorrect()> getTimingCorrect;
        /** Crea un clip MIDI vacio de un compas en la pista y el tiempo dados; devuelve su id. */
        int createMidiClip (int track, double time, double lengthSec = 0.0);
        /** Desplaza la vista para que la pista se vea. */
        void scrollToTrack (int track);
        void insertMidi (std::shared_ptr<MidiClipData>, int track, double time, const juce::String& actionName);

        Session& getSession() noexcept { return session; }
        void zoomIn();
        void zoomOut();
        void zoomFull();
        void zoomToSelection();
        double getViewStart() const noexcept { return viewStart; }
        double getViewEnd() const;

        bool showVolume = true, showPan = false, editEnvelopes = false;

        /** Inserta archivos en la pista/tiempo indicados (o pista seleccionada/cursor). */
        void insertFiles (const juce::StringArray& files, int track, double time);
        void insertAudio (std::shared_ptr<ClipAudio> audio, int track, double time, const juce::String& actionName);

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void filesDropped (const juce::StringArray& files, int x, int y) override;

        // Para TrackHeader
        void selectTrack (int index);
        void trackChanged (int index, const std::function<void (Track&)>& fn, const juce::String& action, bool live);
        void endTrackGesture (const juce::String& action);

        // Acciones de clip (comandos)
        void splitSelectedClip();
        void duplicateSelectedClip();
        void deleteSelectedClip();
        std::function<void (const Clip&)> onEditClipInWave;

    private:
        Session& session;
        juce::AudioFormatManager& formats;
        juce::ApplicationCommandManager& commands;
        juce::OwnedArray<TrackHeader> headers;
        juce::ScrollBar hScroll { false }, vScroll { true };
        juce::TextButton volEnvBtn { "Env. volumen" }, panEnvBtn { "Env. paneo" }, editEnvBtn { "Editar envolventes" },
                         addTrackBtn { "+ Pista" }, addMidiBtn { "+ MIDI" }, addBusBtn { "+ Bus" }, busMixBtn { "Consola (F6)" }, insertBtn { "Insertar audio..." },
                         mixdownBtn { "Mezcla final..." }, autoBtn { "Automatizacion: no" };
        juce::String autoTarget;   // carril de automatizacion mostrado ("" = ninguno)
        int dragAutoTrack = -1, dragAutoPoint = -1;
        void showAutoMenu();
        float autoValueToY (float v, juce::Rectangle<int> lane) const;
        float yToAutoValue (float y, juce::Rectangle<int> lane) const;
        int autoPointAt (int track, juce::Point<float>) const;
        bool autoMouseDown (const juce::MouseEvent&);
        void drawAutomation (juce::Graphics&, int track, juce::Rectangle<int> lane);
        juce::Slider masterVol { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::Label masterLabel { {}, "Maestro" };

        double viewStart = 0.0, pps = 50.0; // pixeles por segundo
        int trackH = 84, scrollY = 0;
        juce::int64 lastPlayPos = -1;

        enum class Drag { none, select, moveClip, trimLeft, trimRight, envPoint };
        Drag drag = Drag::none;
        int dragTrack = -1, dragClipIdx = -1, dragEnvPoint = -1;
        bool dragIsPan = false;
        double dragAnchorTime = 0.0, dragClipStart0 = 0.0, dragClipOffset0 = 0.0, dragClipLength0 = 0.0;
        int dragTrack0 = 0;
        Envelope dragVol0, dragPan0;

        static constexpr int headerW = 210, rulerH = 22, toolbarH = 30, scrollSize = 14;

        juce::Rectangle<int> lanesArea() const;
        juce::Rectangle<int> rulerArea() const;
        juce::Rectangle<int> laneRect (int track) const;
        int trackAtY (int y) const;
        double xToTime (float x) const;
        float timeToX (double t) const;
        int clipIndexAt (int track, double t) const;
        juce::Rectangle<float> clipRect (int track, const Clip&) const;
        float envValueToY (const Clip&, bool isPan, float v, juce::Rectangle<float> r) const;
        float yToEnvValue (bool isPan, float y, juce::Rectangle<float> r) const;
        int envPointAt (int track, int clipIdx, bool isPan, juce::Point<float> p) const;
        Clip* findClip (int id, int* trackOut = nullptr);
        double snap (double t, int ignoreClipId) const;

        void layoutHeaders();
        void updateScrollBars();
        void clipMenu (int track, int clipIdx);
        void drawClip (juce::Graphics&, int track, const Clip&, juce::Rectangle<float>);
        void drawMidiNotes (juce::Graphics&, const Clip&, juce::Rectangle<float>, juce::Colour);
        void drawEnvelope (juce::Graphics&, const Clip&, bool isPan, juce::Rectangle<float>);

        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void timerCallback() override;
        void scrollBarMoved (juce::ScrollBar*, double) override;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MultitrackView)
    };

    /** Mezclador de buses auxiliares (volumen, paneo, mute, nombre). */
    class BusMixer : public juce::Component, private juce::ChangeListener
    {
    public:
        explicit BusMixer (Session&);
        ~BusMixer() override;
        void resized() override;
        void paint (juce::Graphics&) override;

    private:
        Session& session;
        struct Strip
        {
            std::unique_ptr<juce::Label> name;
            std::unique_ptr<juce::Slider> vol, pan;
            std::unique_ptr<juce::ToggleButton> mute;
        };
        std::vector<Strip> strips;
        juce::TextButton addBtn { "+ Agregar bus" };
        void rebuild();
        void changeListenerCallback (juce::ChangeBroadcaster*) override;
    };
}
