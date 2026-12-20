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
    std::printf ("%s\n", failures == 0 ? "TODO BIEN" : "HAY FALLOS");
    return failures == 0 ? 0 : 1;
}
