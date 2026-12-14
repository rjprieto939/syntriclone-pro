#pragma once
#include "seq/Sequencer.h"

/** Exportar para otro DAW (Ableton, FL Studio, Cubase, Studio One, Bitwig, Reaper, Pro Tools, Logic):
    una carpeta con las pistas de audio alineadas desde el inicio, la cancion en MIDI (una pista por
    canal), un proyecto .dawproject (formato abierto: Studio One, Bitwig, Cubase), un proyecto de
    REAPER (.rpp) y un LEEME con los pasos para cada programa. */
namespace syntri::seq
{
    /** Notas de la cancion (modo SONG) o del patron actual, en ticks absolutos, por canal del rack. */
    std::map<int, std::vector<Note>> flattenArrangement (const SequencerEngine&, bool songMode);

    struct DawStem
    {
        juce::String name;          // nombre de la pista
        juce::String audioFile;     // ruta relativa dentro de la carpeta ("Audio/...wav"); vacio = solo MIDI
        double seconds = 0;         // duracion del audio
        int channel = -1;           // canal del rack (para su MIDI)
        float volume = 1, pan = 0;  // pan -1..1
        juce::Colour colour { 0xff6fa8dc };
    };

    struct DawProjectInfo
    {
        juce::String title;
        double bpm = 120, sampleRate = 44100;
        int beatsPerBar = 4;
        double lengthBeats = 16;
        std::vector<DawStem> stems;
        std::map<int, std::vector<Note>> notes;   // MIDI por canal
        std::map<int, juce::String> channelNames;
    };

    bool writeArrangementMidi (const juce::File&, const DawProjectInfo&, juce::String& error);
    juce::String makeReaperProject (const DawProjectInfo&);
    juce::String makeDawProjectXml (const DawProjectInfo&);
    juce::String makeDawProjectMetadata (const DawProjectInfo&);
    /** Empaqueta el .dawproject (zip con project.xml, metadata.xml y el audio de 'folder'). */
    bool writeDawProject (const juce::File& target, const juce::File& folder, const DawProjectInfo&, juce::String& error);
    juce::String makeReadme (const DawProjectInfo&, const juce::String& folderName);
}
