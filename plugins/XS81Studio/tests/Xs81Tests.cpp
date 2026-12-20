// Pruebas del XS-81 con el sistema y las ROM del usuario (variable XS81_ROMS). Sin ROM, la prueba se salta.
#include "core/DmxMachine.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
static std::vector<uint8_t> load (const std::string& p) { std::ifstream f (p, std::ios::binary); return std::vector<uint8_t> ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>()); }
static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s %s\n", ok ? "OK  " : "FALLO", what); if (! ok) ++failures; }

int main()
{
    const char* env = std::getenv ("XS81_ROMS");
    if (env == nullptr) { std::printf ("XS81_ROMS no definido: prueba saltada\n"); return 0; }
    const std::string d (env);
    xs81::DmxMachine m;
    check (m.loadSystem (load (d + "/DMXF0.BIN"), load (d + "/DMXF1.BIN")), "sistema 2.21 cargado");
    const char* kit[7] = { "KICK64.BIN", "REGSNAR.BIN", "DXHATS.BIN", "DXTOM.BIN", "DXTOM.BIN", "TAMBRIM.BIN", "DXSHAKE.BIN" };
    for (int v = 0; v < 7; ++v) m.loadVoiceRom (v, load (d + "/" + kit[v]));
    std::vector<uint8_t> cym;
    for (auto n : { "DXCR1F0.BIN", "DXCR1F1.BIN", "DXCR1F2.BIN", "DXCR1F3.BIN", "PERID50.BIN", "PERID51.BIN", "PERID52.BIN", "PERID53.BIN" })
    { auto r = load (d + "/" + n); cym.insert (cym.end(), r.begin(), r.end()); }
    m.loadVoiceRom (7, cym);
    m.reset();
    float pk[10] {};
    auto run = [&] (double s) { float o[10]; for (int i = 0; i < (int) (s * xs81::DmxMachine::kRate); ++i) { m.step (o); for (int c = 0; c < 10; ++c) pk[c] = std::max (pk[c], std::abs (o[c])); } };
    auto press = [&] (int port, int bit) { m.buttons[(size_t) port] |= uint8_t (1 << bit); run (0.06); m.buttons[(size_t) port] &= uint8_t (~(1 << bit)); run (0.15); };
    run (1.0);
    std::printf ("  pantalla al encender: [%s]\n", m.displayText().c_str());
    run (4.0);
    std::printf ("  pantalla despues:     [%s]\n", m.displayText().c_str());
    check (m.displayText().find ("SELECT") != std::string::npos, "arranca hasta SELECT SEQ");
    const char* names[3][8] = { { "BASS 1", "SNARE 1", "HH CLOSED", "TOM 1", "TOM 4", "RIDE 1", "TAMB 1", "SHAKE 1" },
                                { "BASS 2", "SNARE 2", "HH ACCENT", "TOM 2", "TOM 5", "RIDE 2", "TAMB 2", "SHAKE 2" },
                                { "BASS 3", "SNARE 3", "HH OPEN", "TOM 3", "TOM 6", "CRASH", "RIMSHOT", "CLAPS" } };
    int sounding = 0;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 8; ++c)
        {
            for (auto& p : pk) p = 0;
            const auto before = m.triggerCount;
            press (5 - r, c);
            run (0.15);
            const bool ok = m.triggerCount > before && pk[2 + (c == 5 ? 7 : c == 6 ? 5 : c == 7 ? 6 : c)] > 0.005f;
            sounding += ok;
            std::printf ("  %-10s mezcla L %.3f R %.3f %s\n", names[r][c], pk[0], pk[1], ok ? "" : "<- sin sonido");
        }
    check (sounding == 24, "las 24 teclas de instrumentos suenan");

    // Grabar (RECORD sostenido + PLAY) golpes de bombo fuera de tiempo con QUANTIZE = 1/16 (de fabrica) y
    // comprobar que al reproducir caen en la rejilla. Tempo de fabrica 80: semicorchea = 0,1875 s.
    {
        double t = 0; std::vector<double> trig; uint64_t last = m.triggerCount; bool logT = false;
        auto runT = [&] (double s) { float o[10]; const int n = (int) (s * xs81::DmxMachine::kRate); for (int i = 0; i < n; ++i) { m.step (o); t += 1.0 / xs81::DmxMachine::kRate; if (m.triggerCount != last) { last = m.triggerCount; if (logT) trig.push_back (t); } } };
        auto tap = [&] (int port, int bit) { m.buttons[(size_t) port] |= uint8_t (1 << bit); runT (0.04); m.buttons[(size_t) port] &= uint8_t (~(1 << bit)); };
        runT (0.5);
        m.buttons[2] |= 1; runT (0.1); tap (2, 4); const double t0 = t; m.buttons[2] &= uint8_t (~1);
        std::printf ("  grabando: [%s]\n", m.displayText().c_str());
        const double hits[] = { 0.80, 1.55, 2.30 };
        for (double h : hits) { while (t - t0 < h) runT (0.001); tap (5, 0); }
        while (t - t0 < 6.0) runT (0.01);
        tap (2, 4); runT (0.3);
        tap (2, 4); const double p0 = t; logT = true;
        while (t - p0 < 3.0) runT (0.01);
        logT = false; tap (2, 4); runT (0.2);
        bool onGrid = trig.size() >= 3;
        for (size_t i = 1; i < trig.size() && i < 3; ++i)
        {
            const double steps = (trig[i] - trig[i - 1]) / 0.1875;
            std::printf ("  entre golpes: %.3f semicorcheas\n", steps);
            onGrid = onGrid && std::abs (steps - std::round (steps)) < 0.03;
        }
        check (onGrid, "QUANTIZE 1/16: lo grabado fuera de tiempo suena en la rejilla");
    }
    std::printf ("%s\n", failures == 0 ? "TODO BIEN" : "HAY FALLOS");
    return failures == 0 ? 0 : 1;
}
