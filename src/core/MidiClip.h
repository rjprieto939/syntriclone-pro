#pragma once
#include <JuceHeader.h>
#include "seq/SeqTypes.h"

/** Clips MIDI de la multipista: notas en segundos, eventos por bloque, cuantizacion (Timing Correct
    de la MPC), archivos .mid y captura en vivo desde controladores USB. */
namespace syntri
{
    struct MidiNote
    {
        double start = 0.0;    // segundos desde el inicio del material del clip
        double length = 0.25;  // segundos
        int note = 60;
        int velocity = 100;    // 1..127
    };

    struct MidiClipData
    {
        std::vector<MidiNote> notes;   // ordenadas por inicio
        juce::String name;
    };

    namespace midiclip
    {
        /** Eventos de las notas de un clip dentro del bloque [blockStart, blockStart + n) (muestras de la sesion).
            El clip empieza en clipStart (s), muestra su material desde offset (s) y dura length (s).
            Las notas cortadas por el final del clip se apagan en el final. */
        void collectEvents (const MidiClipData&, double clipStart, double offset, double length, double sampleRate,
                            juce::int64 blockStart, int numSamples, juce::MidiBuffer& out);

        juce::String toString (const MidiClipData&);
        std::shared_ptr<MidiClipData> fromString (const juce::String&);
        void sortNotes (MidiClipData&);

        /** Archivo .mid (todas las pistas fusionadas). bpm = tempo del archivo (120 si no trae). */
        std::shared_ptr<MidiClipData> fromMidiFile (const juce::File&, double& bpm, juce::String& error);
        bool toMidiFile (const MidiClipData&, double bpm, const juce::File&);

        /** Segundos por tick a 96 PPQ. */
        inline double secondsPerTick (double bpm) { return 60.0 / (juce::jmax (20.0, bpm) * seq::PPQ); }
        /** Cuantiza los inicios (rejilla de la sesion: compas 1 en t = 0) con Timing Correct. */
        std::shared_ptr<MidiClipData> quantize (const MidiClipData&, double clipStartInSession, double bpm, const seq::TimingCorrect&);
    }

    /** Graba lo que se toca en el controlador: marca de tiempo de cada mensaje -> segundos de la sesion. */
    class MidiRecorder : public juce::MidiInputCallback
    {
    public:
        /** anchorMs = reloj (Time::getMillisecondCounterHiRes) cuando la sesion estaba en anchorSec.
            latencySec = salida del dispositivo (lo que se oye llega tarde: se descuenta). */
        void start (double anchorMs, double anchorSec, double latencySec);
        bool isActive() const noexcept { return active.load(); }
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
        /** Mensaje con su marca de reloj en ms (para las pruebas y el teclado en pantalla). */
        void add (const juce::MidiMessage&, double clockMs);
        /** Termina la toma: notas relativas a clipStart (s de la sesion); las colgadas se cierran en endSec. */
        std::shared_ptr<MidiClipData> stop (double clipStart, double endSec);

    private:
        juce::CriticalSection lock;
        std::vector<std::pair<double, juce::MidiMessage>> events;   // segundos de la sesion
        std::atomic<bool> active { false };
        double anchorMs = 0.0, anchorSec = 0.0, latency = 0.0;
    };
}
