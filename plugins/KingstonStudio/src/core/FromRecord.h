// De una grabacion separada en pistas a un riddim: tempo, patron de bateria con sus propios golpes, y bucles de bajo e instrumentos
#pragma once
#include "core/Samples.h"

namespace kingston
{
struct RecordStems { std::vector<float> drums, bass, other; double rate = 44100; };
struct RecordHit { int step = 0, kind = 0, zone = 0; float level = 1; };      // kind: 0 bombo, 1 caja, 2 tom o percusion, 3 charles
struct RecordPart { int bar = 0; std::vector<RecordHit> hits; };              // ocho compases, en semicorcheas
struct RecordRiddim
{
    double bpm = 0, start = 0;                    // segundo del primer compas
    std::vector<RecordPart> parts; Sample drums[4], bass, other; float drumPeak = 1;
    std::string error;
};
RecordRiddim riddimFromRecord (const RecordStems& s);
}
