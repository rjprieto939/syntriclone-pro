#pragma once
#include "fx/rtconsole/RtDsp.h"
#include <array>
#include <atomic>

/** RETRACKER RT-8: grabadora digital de 8 pistas (20 bits) dentro de la consola, como en Retracker.
    Graba lo que elijas de la consola (estereo L / R, grupos 1-4, DUB FX o la salida de cualquier canal)
    en la posicion de la cancion, con la etapa de entrada analogica (+4 dBu / -10 dBV, calidez), la
    maquina (digital 20 bits con dither TPDF, cinta 1/4" a 15 o 7,5 ips o casete) y pinchado automatico
    entre LOCATE 1 y LOCATE 2. Lo grabado vuelve a la consola como canales "tape_1".."tape_8". */
namespace syntri::rtc
{
    struct TapeSettings
    {
        std::array<int, 8> arm {};
        std::array<juce::String, 8> src { "stL", "stR", "", "", "", "", "", "" };
        std::array<float, 8> vol {}, pan { -1, 1, 0, 0, 0, 0, 0, 0 };
        float pitch = 0, warmth = 35;
        bool hot = false, digital = false, dither = true, autoPlay = false, autoReturn = false, autoRec = false, nr = true;
        juce::String clock = "int", monitor = "console", model = "digital20", quality = "std";
        std::array<double, 4> locs { -1, -1, -1, -1 };   // < 0 = vacio
        juce::var toVar() const;
        static TapeSettings fromVar (const juce::var&);
    };

    class TapeMachine
    {
    public:
        static constexpr int numTracks = 8;
        void prepare (double sampleRate, int maxBlock);
        /** Hilo de mensajes: ajustes (las fuentes se traducen a codigos para la consola). */
        void setSettings (const TapeSettings&, const juce::StringArray& channelRoles);
        /** Hilo de mensajes: longitud de la cinta (la cancion); conserva lo grabado. */
        void setLength (juce::int64 samples);
        juce::int64 getLength() const { return length; }
        double getSampleRate() const { return sr; }

        /** Codigo de la fuente de cada pista: -1 nada, 0 estereo L, 1 estereo R, 2..5 grupos, 6 DUB, 100+i canal i. */
        int sourceCode (int track) const { return codes[(size_t) track].load(); }
        bool wantsTaps() const { return active.load(); }

        /** Hilo de audio: la consola entrega sus tomas (8 x n) y la posicion del bloque en la cancion. */
        void setBlockPosition (juce::int64 pos, bool playing) { blockPos = pos; blockPlaying = playing; }
        void process (const float* const* taps, int n, float* outL, float* outR);

        std::atomic<bool> rec { false };
        std::array<std::atomic<float>, numTracks> meter {};
        std::array<std::atomic<bool>, numTracks> clip {};
        std::array<std::atomic<bool>, numTracks> dirty {};   // grabado algo nuevo (pendiente de guardar)

        /** Pistas grabadas (lectura/escritura en el hilo de mensajes solo con el transporte parado o con lock). */
        const std::vector<float>& track (int i) const { return data[(size_t) i]; }
        bool hasTrack (int i) const { return has[(size_t) i].load(); }
        void setTrack (int i, std::vector<float> samples);
        void eraseTrack (int i);
        /** Reserva la pista (en silencio) antes de grabar: el hilo de audio no reserva memoria. */
        void ensureTrack (int i);
        juce::SpinLock& getLock() { return lock; }

    private:
        double sr = 44100;
        int block = 512;
        juce::int64 length = 0;
        std::array<std::atomic<int>, numTracks> codes;
        std::atomic<bool> active { false };
        std::atomic<juce::int64> blockPos { 0 };
        std::atomic<bool> blockPlaying { false };
        // ajustes vivos (copiados en el hilo de audio con try-lock)
        TapeSettings pending, live;
        bool settingsDirty = false;
        juce::SpinLock lock;   // protege data, pending
        std::array<std::vector<float>, numTracks> data;
        std::array<std::atomic<bool>, numTracks> has {};
        std::array<Machine, numTracks / 2> machines;
        juce::String machineModel;
        std::vector<float> work[numTracks];
        float err[numTracks] {}, prevV[numTracks] {};
        juce::Random rnd;
        Smooth volS[numTracks], panS[numTracks];
    };
}
