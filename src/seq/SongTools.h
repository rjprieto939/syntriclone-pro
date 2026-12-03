#pragma once
#include "seq/Sequencer.h"

namespace syntri::seq
{
    /** Divide un bloque de la Playlist en un bloque por canal (y por pad si splitPads), cada uno en una pista libre.
        Devuelve cuantos bloques quedaron. */
    int splitClipByChannels (SequencerEngine&, int clipId, bool splitPads);
    /** Ajusta a la rejilla (ticks) el inicio y la duracion de los bloques y los puntos de automatizacion de la cancion. */
    void quantizeSong (Song&, int grid);
    /** Copia las pistas (canales) elegidas del patron 'from' al 'to', anadiendo o reemplazando. Devuelve las notas copiadas. */
    int copyTracks (SequencerEngine&, int from, int to, const std::vector<int>& channels, bool replace, bool withAutomation);
}
