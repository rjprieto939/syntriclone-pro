#pragma once
#include <JuceHeader.h>

/** Tipos del secuenciador estilo MPC: resolucion fija de 96 PPQ (pulsos por negra). */
namespace syntri::seq
{
    constexpr int PPQ = 96;                 // 96 ticks por negra (MPC60 / MPC3000)
    constexpr int ticksPerBar4_4 = PPQ * 4; // 384 ticks por compas de 4/4

    /** Divisiones de Timing Correct / Note Repeat (en ticks a 96 PPQ). */
    enum class Division { off = 0, q4, q8, q8t, q16, q16t, q32, q32t, q64 };

    inline int divisionTicks (Division d)
    {
        switch (d)
        {
            case Division::q4:   return 96;
            case Division::q8:   return 48;
            case Division::q8t:  return 32;
            case Division::q16:  return 24;
            case Division::q16t: return 16;
            case Division::q32:  return 12;
            case Division::q32t: return 8;
            case Division::q64:  return 6;
            default:             return 1;
        }
    }

    inline juce::String divisionName (Division d)
    {
        switch (d)
        {
            case Division::q4:   return "1/4";
            case Division::q8:   return "1/8";
            case Division::q8t:  return "1/8(3)";
            case Division::q16:  return "1/16";
            case Division::q16t: return "1/16(3)";
            case Division::q32:  return "1/32";
            case Division::q32t: return "1/32(3)";
            case Division::q64:  return "1/64";
            default:             return "OFF";
        }
    }

    /** Timing Correct: cuantizacion + swing (50-75 %) + fuerza + desplazamiento. */
    struct TimingCorrect
    {
        Division division = Division::q16;
        int swing = 50;        // 50 = sin swing ... 75 = swing maximo (solo 1/8 y 1/16, como la MPC)
        int strength = 100;    // 0-100 %
        int shiftTicks = 0;    // desplazamiento fijo (+/-)

        /** Ticks que se retrasan las notas pares de la rejilla (1/8 o 1/16). */
        int swingOffsetTicks() const
        {
            if (division != Division::q8 && division != Division::q16)
                return 0;
            const int pair = divisionTicks (division) * 2; // duracion de 2 notas de la rejilla
            // La primera nota del par dura swing% del par (definicion de Roger Linn)
            return juce::roundToInt ((juce::jlimit (50, 75, swing) - 50) / 100.0 * pair);
        }

        /** Posicion corregida de un tick. */
        juce::int64 apply (juce::int64 tick) const
        {
            if (division == Division::off)
                return tick + shiftTicks;
            const int g = divisionTicks (division);
            juce::int64 slot = (tick + g / 2) / g;           // rejilla mas cercana (sin swing)
            juce::int64 target = slot * g + ((slot & 1) ? swingOffsetTicks() : 0);
            // Con swing, comprobar si la rejilla vecina (con swing) queda mas cerca
            for (juce::int64 s : { slot - 1, slot + 1 })
            {
                if (s < 0) continue;
                const juce::int64 alt = s * g + ((s & 1) ? swingOffsetTicks() : 0);
                if (std::abs (alt - tick) < std::abs (target - tick))
                    target = alt;
            }
            const juce::int64 moved = tick + (juce::int64) std::llround ((double) (target - tick) * strength / 100.0);
            return std::max<juce::int64> (0, moved + shiftTicks);
        }
    };

    struct Note
    {
        juce::int64 tick = 0;   // inicio en ticks (96 PPQ)
        int length = 24;        // duracion en ticks
        int note = 36;          // nota MIDI (pads: 36..99)
        int velocity = 100;     // 1..127
        int id = 0;
        int tune = 0;           // semitonos (16 LEVELS TUNE / NOTE VARIATION de la MPC)
        bool muted = false;     // silenciada en el piano roll (no suena, se conserva)
    };

    struct Track
    {
        juce::String name;
        int program = 0;        // canal del Channel Rack que suena (sampler / sinte / VSTi)
        bool mute = false, solo = false;
        std::vector<Note> notes; // ordenadas por tick
        void sort() { std::stable_sort (notes.begin(), notes.end(), [] (auto& a, auto& b) { return a.tick < b.tick; }); }
    };

    /** Carril de automatizacion de un patron (clip de automatizacion estilo FL).
        param: "vol" / "pan" del canal, "p:<id>" parametro de sinte nativo, "vst:<n>" parametro de VSTi.
        Valores normalizados 0..1. */
    struct SeqAutomation
    {
        int channel = 1;
        juce::String param;
        std::vector<std::pair<juce::int64, float>> points; // (tick, valor) ordenados
        float valueAt (juce::int64 tick) const
        {
            if (points.empty()) return 0.0f;
            if (tick <= points.front().first) return points.front().second;
            if (tick >= points.back().first) return points.back().second;
            auto it = std::upper_bound (points.begin(), points.end(), tick, [] (juce::int64 t, const std::pair<juce::int64, float>& p) { return t < p.first; });
            const auto& b = *it;
            const auto& a = *(it - 1);
            return a.second + (b.second - a.second) * (float) (tick - a.first) / (float) juce::jmax ((juce::int64) 1, b.first - a.first);
        }
    };

    /** Secuencia (patron): como en la MPC, hasta 99 secuencias de hasta 64 pistas. */
    struct Sequence
    {
        std::vector<SeqAutomation> automation;
        juce::String name { "Secuencia 01" };
        int bars = 2;
        int beatsPerBar = 4;    // compas x/4
        double bpm = 90.0;
        bool loop = true;
        juce::uint32 colour = 0;   // color del patron en la Playlist (0 = automatico)
        std::vector<Track> tracks;
        juce::int64 lengthTicks() const { return (juce::int64) bars * beatsPerBar * PPQ; }
    };

    /** Bloque de patron en la Playlist (modo cancion). Posiciones en ticks (compas de 4/4 = 384). */
    struct PlaylistClip
    {
        int sequence = 0;
        int track = 0;
        int start = 0;          // inicio en la cancion (ticks)
        int length = 2 * ticksPerBar4_4; // duracion (ticks); el patron se repite dentro del bloque
        int offset = 0;         // desde que tick del patron empieza (recorte por la izquierda)
        int channel = -1;       // -1 = todos los canales del patron; >= 0 = solo ese canal (arreglo por canales)
        int note = -1;          // -1 = todas las notas; >= 0 = solo esa nota (un pad de la bateria)
        int id = 0;
        int groove = -2;        // -2 = el del canal; -1 = sin groove; >= 0 = plantilla de la biblioteca
        float grooveAmount = 1.0f;
        int end() const { return start + length; }
    };

    /** Cancion: pistas de la Playlist con bloques de patrones y automatizacion propia (estilo FL Studio). */
    /** Seccion de la guia de estructura de la cancion (intro, verso, coro...). */
    struct SongSection
    {
        juce::String name;
        int startBar = 0;
        int bars = 8;
    };

    struct Song
    {
        /** Guia de estructura (opcional): solo orienta, no cambia lo que suena. */
        std::vector<SongSection> sections;
        juce::String structure;
        bool showSections = true;
        std::vector<PlaylistClip> clips;
        /** Automatizacion de la cancion (ticks absolutos): manda sobre la de los patrones. */
        std::vector<SeqAutomation> automation;
        int numTracks = 16;
        std::vector<bool> trackMute = std::vector<bool> (64, false);
        std::vector<bool> trackSolo = std::vector<bool> (64, false);
        /** Volumen de la pista de la Playlist (0..1.27): escala la fuerza de las notas de sus bloques. */
        std::vector<float> trackVol = std::vector<float> (64, 1.0f);
        bool audible (int track) const
        {
            if (track < 0 || track >= (int) trackMute.size()) return true;
            if (trackMute[(size_t) track]) return false;
            for (size_t i = 0; i < trackSolo.size(); ++i) if (trackSolo[i]) return trackSolo[(size_t) track];
            return true;
        }
        float volumeOf (int track) const { return track >= 0 && track < (int) trackVol.size() ? trackVol[(size_t) track] : 1.0f; }
        std::vector<juce::String> trackNames = std::vector<juce::String> (64);
        /** Bucle global: con loop, la cancion vuelve a empezar; con una zona marcada en la regla (loopEnd > loopStart) solo se repite esa zona. */
        bool loop = true;
        int loopStart = 0, loopEnd = 0;
        bool hasRegion() const { return loop && loopEnd > loopStart; }
        /** Bucle propio de cada pista: su zona se repite sin parar hasta el final de la cancion, sin depender de las demas. */
        struct TrackLoop { bool on = false; int start = 0, end = 0; bool active() const { return on && end > start; } int len() const { return end - start; } };
        std::vector<TrackLoop> trackLoop = std::vector<TrackLoop> (64);
        TrackLoop loopOf (int track) const { return track >= 0 && track < (int) trackLoop.size() ? trackLoop[(size_t) track] : TrackLoop(); }
        /** Zona que ocupan los bloques de una pista. */
        std::pair<int, int> extentOf (int track) const { int a = 1 << 30, b = 0; for (auto& c : clips) if (c.track == track) { a = juce::jmin (a, c.start); b = juce::jmax (b, c.end()); } return b > 0 ? std::make_pair (a, b) : std::make_pair (0, 0); }
        int lengthTicks() const
        {
            int e = 0;
            for (auto& c : clips) if (! loopOf (c.track).active()) e = juce::jmax (e, c.end());
            // si solo hay pistas en bucle, la cancion dura lo que tardan en volver a coincidir (4 y 3 compases: 12)
            {
                juce::int64 lcm = 1; int far = 0; bool fromZero = true;
                for (int t = 0; t < (int) trackLoop.size(); ++t)
                    if (const auto l = loopOf (t); l.active() && extentOf (t).second > 0)
                    {
                        far = juce::jmax (far, l.end); fromZero = fromZero && l.start == 0;
                        juce::int64 a = lcm, b = l.len(); while (b != 0) { const auto r = a % b; a = b; b = r; }
                        lcm = juce::jmin ((juce::int64) 1 << 30, lcm / a * l.len());
                    }
                if (far > 0) e = juce::jmax (e, e == 0 && fromZero && lcm <= 256 * ticksPerBar4_4 ? (int) lcm : far);
            }
            for (auto& a : automation)
                if (! a.points.empty()) e = juce::jmax (e, (int) a.points.back().first);
            return e;
        }
        int lengthBars() const { return (lengthTicks() + ticksPerBar4_4 - 1) / ticksPerBar4_4; }
    };

    /** Formato BAR:BEAT:TICK de la pantalla de la MPC (001:01:00). */
    inline juce::String formatBBT (juce::int64 tick, int beatsPerBar = 4)
    {
        const auto bar = tick / ((juce::int64) PPQ * beatsPerBar);
        const auto beat = (tick / PPQ) % beatsPerBar;
        const auto t = tick % PPQ;
        return juce::String (bar + 1).paddedLeft ('0', 3) + ":" + juce::String (beat + 1).paddedLeft ('0', 2) + ":"
               + juce::String (t).paddedLeft ('0', 2);
    }

    /** Reloj exacto a la muestra: la posicion de cada tick se calcula desde el origen (sin acumular error). */
    class Clock
    {
    public:
        void setSampleRate (double sr) { rebase(); rate = sr; }
        void setTempo (double bpm) { rebase(); tempo = juce::jlimit (20.0, 300.0, bpm); }
        double getTempo() const { return tempo; }
        double samplesPerTick() const { return rate * 60.0 / (tempo * PPQ); }

        /** Reinicia el reloj en un tick dado (al pulsar Play o al hacer bucle). */
        void reset (juce::int64 tick) { originTick = (double) tick; originSample = 0; sampleCounter = 0; nextTick = tick; }

        /** Muestra (relativa al reset) en la que cae un tick. */
        juce::int64 sampleOfTick (juce::int64 tick) const
        {
            return originSample + (juce::int64) std::floor (((double) tick - originTick) * samplesPerTick() + 0.5);
        }

        /** Tick en curso en la muestra dada. */
        juce::int64 tickAtSample (juce::int64 s) const
        {
            return (juce::int64) std::floor (originTick + (double) (s - originSample) / samplesPerTick());
        }

        /** Ticks a procesar en el bloque [s0, s0 + n): continua exactamente donde termino el bloque anterior,
            de modo que ningun tick se pierde ni se repite (aunque cambie el tempo o haya redondeos). */
        void blockTicks (juce::int64 s0, int n, juce::int64& t0, juce::int64& t1)
        {
            t1 = tickAtSample (s0 + n - 1);
            while (sampleOfTick (t1 + 1) <= s0 + n - 1) ++t1;
            while (t1 >= nextTick && sampleOfTick (t1) > s0 + n - 1) --t1;
            t0 = nextTick;
            if (t1 >= t0) nextTick = t1 + 1;
        }

        juce::int64 now() const { return sampleCounter; }
        void advance (int n) { sampleCounter += n; }

    private:
        double rate = 44100.0, tempo = 90.0;
        double originTick = 0;          // posicion musical (con fraccion) en originSample
        juce::int64 originSample = 0, sampleCounter = 0, nextTick = 0;

        void rebase()
        {
            // Cambio de tempo: el nuevo origen es la posicion musical exacta de la muestra actual
            // (con fraccion de tick): el tiempo no salta ni deriva.
            if (sampleCounter > 0)
            {
                originTick = originTick + (double) (sampleCounter - originSample) / samplesPerTick();
                originSample = sampleCounter;
            }
        }
    };
}
