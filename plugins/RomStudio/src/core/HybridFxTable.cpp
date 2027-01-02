// Generado por hib/fxtabla.py: paginas, valores y variaciones de los efectos de serie de la ASR-10, leidos de su sistema 3.53; MPC3000 y EB16, segun sus manuales
#include "HybridFx.h"
namespace hybrid
{
void addAsrFx (std::vector<FxAlgo>&);
const std::vector<FxAlgo>& fxAlgos()
{
    static const std::vector<FxAlgo> a = [] { std::vector<FxAlgo> all; addAsrFx (all); const std::vector<FxAlgo> more {
        { "DELAY x3", "MPC3000", { { "DELAY 1 VOL", 0, 100, "%" }, { "DELAY 1 PAN", -50, 50, "pan" }, { "DELAY 1 TIME", 1, 1486, "ms" }, { "DELAY 1 FDBK", 0, 100, "%" }, { "DELAY 2 VOL", 0, 100, "%" }, { "DELAY 2 PAN", -50, 50, "pan" }, { "DELAY 2 TIME", 1, 1486, "ms" }, { "DELAY 2 FDBK", 0, 100, "%" }, { "DELAY 3 VOL", 0, 100, "%" }, { "DELAY 3 PAN", -50, 50, "pan" }, { "DELAY 3 TIME", 1, 1486, "ms" }, { "DELAY 3 FDBK", 0, 100, "%" } },
          { "ECO SIMPLE", "IZQ - CENTRO - DER", "DUB LARGO", "DOBLADO" },
          { { 70, 0, 375, 35, 0, 0, 1486, 0, 0, 0, 1486, 0 }, { 70, -50, 250, 0, 60, 0, 500, 0, 50, 50, 750, 30 }, { 80, -20, 470, 55, 40, 35, 705, 0, 0, 0, 1486, 0 }, { 90, -35, 23, 0, 90, 35, 31, 0, 0, 0, 1, 0 } } },
        { "DIST / RING MOD", "MPC2000XL", { { "DIST GAIN", 0, 99, "" }, { "DIST LEVEL", 0, 99, "" }, { "RING FREQ", 1, 5000, "Hz" }, { "RING DEPTH", 0, 100, "%" } },
          { "DISTORSION", "SUCIO", "TREMOLO", "CAMPANA" },
          { { 45, 80, 2000, 0 }, { 85, 60, 2000, 0 }, { 0, 99, 6, 70 }, { 0, 99, 1400, 80 } } },
        { "4-BAND FILTER", "MPC2000XL", { { "HIGH FREQ", 1000, 16000, "Hz" }, { "HIGH GAIN", -24, 24, "dB" }, { "MID1 FREQ", 100, 12000, "Hz" }, { "MID1 GAIN", -24, 24, "dB" }, { "MID1 Q", 0, 99, "" }, { "MID1 F-MOD", 0, 100, "Hz/10" }, { "MID1 DEPTH", 0, 99, "" }, { "MID2 FREQ", 50, 8000, "Hz" }, { "MID2 GAIN", -24, 24, "dB" }, { "MID2 Q", 0, 99, "" }, { "MID2 F-MOD", 0, 100, "Hz/10" }, { "MID2 DEPTH", 0, 99, "" }, { "LOW FREQ", 30, 1000, "Hz" }, { "LOW GAIN", -24, 24, "dB" } },
          { "BATERIA FUERTE", "TELEFONO", "BARRIDO", "PLANO" },
          { { 10000, 5, 3600, 2, 50, 20, 0, 280, -4, 50, 5, 0, 80, 6 }, { 3500, -24, 1500, 8, 40, 0, 0, 800, 5, 50, 0, 0, 500, -24 }, { 10000, 0, 1500, 12, 20, 5, 70, 400, 6, 30, 3, 50, 100, 0 }, { 10000, 0, 3600, 0, 50, 20, 0, 280, 0, 50, 5, 0, 100, 0 } } },
        { "MODULATION", "MPC2000XL", { { "TYPE", 0, 6, "=PHASER|FLANGE|CHORUS|ROTARY SP|AUTOPAN|PITCH SHIFT|PITCH+FBACK" }, { "SPEED", 1, 150, "Hz/10" }, { "DEPTH", 0, 99, "" }, { "FEEDBACK", -99, 99, "" }, { "TUNE", -1200, 1200, "ct" }, { "DELAY", 0, 335, "ms" }, { "MIX", 0, 100, "%" } },
          { "PHASER", "FLANGE", "CHORUS", "ROTARY", "AUTOPAN", "OCTAVA ABAJO", "ESCALERA" },
          { { 0, 4, 70, 50, 0, 0, 100 }, { 1, 3, 60, 60, 0, 0, 100 }, { 2, 8, 45, 0, 0, 0, 100 }, { 3, 62, 60, 0, 0, 0, 100 }, { 4, 20, 60, 0, 0, 0, 100 }, { 5, 1, 0, 0, -1200, 0, 100 }, { 6, 1, 0, 60, 100, 180, 100 } } },
        { "ECHO", "MPC2000XL", { { "TYPE", 0, 3, "=MONO LEFT|MONO L+R|X-OVER|STEREO" }, { "TIME", 1, 670, "ms" }, { "FEEDBACK", 0, 99, "%" }, { "HF DAMPING", 200, 20000, "Hz" }, { "L/R OFFSET", -100, 100, "%" }, { "LEVEL", 0, 100, "%" } },
          { "ECO MONO", "PING PONG", "ESTEREO", "DUB" },
          { { 1, 335, 40, 9000, 0, 80 }, { 2, 300, 55, 7000, 50, 80 }, { 3, 500, 35, 12000, 25, 80 }, { 1, 620, 72, 2500, 0, 90 } } },
        { "REVERB", "MPC2000XL", { { "TYPE", 0, 7, "=HALL|LARGE HALL|SMALL HALL|LARGE ROOM|SMALL ROOM|GATED 1|GATED 2|REVERSE" }, { "DECAY TIME", 10, 1000, "s/100" }, { "PRE-DELAY", 0, 200, "ms" }, { "HF DAMPING", 200, 20000, "Hz" }, { "LF DAMPING", 10, 500, "Hz" }, { "DIFFUSION", 0, 99, "" }, { "LEVEL", 0, 100, "%" } },
          { "SALA", "CUARTO", "PUERTA", "AL REVES" },
          { { 0, 220, 20, 7000, 60, 80, 80 }, { 4, 70, 4, 9000, 100, 85, 80 }, { 5, 90, 0, 12000, 60, 90, 90 }, { 7, 110, 0, 9000, 60, 90, 90 } } },
    }; all.insert (all.end(), more.begin(), more.end()); return all; }();
    return a;
}
}
