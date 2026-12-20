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
            m.newTriggers = 0;
            press (5 - r, c);
            run (0.15);
            for (int v = 0; v < 8; ++v) if ((m.newTriggers >> v) & 1) std::printf ("  [voz %d variante %d] ", v, m.lastVariant[(size_t) v]);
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

        if (std::getenv ("XS81_WIN"))
        {
            // diagnostico: en que momento (respecto al golpe) borra una pulsacion de ERASE + bombo
            const double first = trig.empty() ? 0.0 : trig[0] - p0;
            std::printf ("  primer golpe a %.3f s del PLAY\n", first);
            for (double d = -0.20; d <= 0.201; d += 0.04)
            {
                m.buttons[2] |= 1; runT (0.1); tap (2, 4); const double r0 = t; m.buttons[2] &= uint8_t (~1);
                while (t - r0 < first + d - 0.03) runT (0.001);
                m.buttons[2] |= 2; runT (0.03); m.buttons[5] |= 1; runT (0.06); m.buttons[5] &= uint8_t (~1); runT (0.03); m.buttons[2] &= uint8_t (~2);
                runT (0.3); tap (2, 4); runT (0.3);
                tap (2, 4); const auto c0 = m.triggerCount; runT (6.5); const auto c = m.triggerCount - c0; tap (2, 4); runT (0.3);
                std::printf ("  d=%+.2f -> golpes %llu\n", d, (unsigned long long) c);
            }
        }
        // TEMPO: a 160 lo grabado suena el doble de rapido
        {
            tap (2, 5); runT (0.3);
            for (int d : { 1, 6, 0 }) { const auto k = d >= 2 ? std::pair<int,int> { 0, d - 2 } : std::pair<int,int> { 1, d }; tap (k.first, k.second); runT (0.25); }
            std::printf ("  tempo nuevo: [%s]\n", m.displayText().c_str());
            tap (2, 5); runT (0.3);
            trig.clear(); tap (2, 4); const double q0 = t; logT = true;
            while (t - q0 < 2.0) runT (0.01);
            logT = false; tap (2, 4); runT (0.3);
            const double gap = trig.size() >= 2 ? trig[1] - trig[0] : 0.0;
            std::printf ("  a 160: entre golpes %.3f s (a 80 eran 0,750 s)\n", gap);
            check (std::abs (gap - 0.375) < 0.01, "TEMPO cambia la velocidad del secuenciador");
            tap (2, 5); runT (0.3);
            for (int d : { 0, 8, 0 }) { const auto k = d >= 2 ? std::pair<int,int> { 0, d - 2 } : std::pair<int,int> { 1, d }; tap (k.first, k.second); runT (0.25); }
            tap (2, 5); runT (0.3);
        }
        // ERASE al vuelo: grabando, ERASE + tecla del bombo sostenidas borran los golpes de bombo
        auto countPlay = [&] { tap (2, 4); const auto c0 = m.triggerCount; runT (6.5); const auto c = m.triggerCount - c0; tap (2, 4); runT (0.3); return c; };
        const auto before = countPlay();
        m.buttons[2] |= 1; runT (0.1); tap (2, 4); m.buttons[2] &= uint8_t (~1);
        runT (0.3);
        std::printf ("  borrando: [%s]\n", m.displayText().c_str());
        {   // como el procesador: ERASE y bombo sostenidos una vuelta entera, con el KeyFeeder
            xs81::KeyFeeder feeder;
            std::array<uint8_t, 6> held {};
            held[2] = 2; runT (0.05); held[5] = 1;
            float o[10];
            for (double e0 = t; t - e0 < 7.0; t += 1.0 / xs81::DmxMachine::kRate)
            {
                feeder.beforeStep (m, held, t);
                m.step (o);
                const uint8_t tr = m.newTriggers; m.newTriggers = 0;
                feeder.afterStep (tr, held, t);
            }
            last = m.triggerCount;
            std::printf ("  borrando (fin): [%s]\n", m.displayText().c_str());
        }
        m.buttons[5] &= uint8_t (~1); m.buttons[2] &= uint8_t (~2);
        tap (2, 4); runT (0.3);
        const auto after = countPlay();
        if (std::getenv ("XS81_EDBG"))
        {
            // diagnostico: segunda tanda de borrado y conteo
            m.buttons[2] |= 1; runT (0.1); tap (2, 4); m.buttons[2] &= uint8_t (~1); runT (0.3);
            m.buttons[2] |= 2; runT (0.05);
            for (double e0 = t; t - e0 < 13.0;) { if (((int) (t / 0.06)) & 1) m.buttons[5] &= uint8_t (~1); else m.buttons[5] |= 1; runT (0.001); }
            m.buttons[5] &= uint8_t (~1); m.buttons[2] &= uint8_t (~2); tap (2, 4); runT (0.3);
            std::printf ("  tras otra tanda: %llu\n", (unsigned long long) countPlay());
        }
        std::printf ("  golpes en 6,5 s: antes %llu, despues de ERASE %llu\n", (unsigned long long) before, (unsigned long long) after);
        check (before >= 3 && after == 0, "ERASE + tecla grabando borra los golpes de ese instrumento");
    }
    // TEMPO: la tecla TEMPO muestra el tempo; < > lo cambian (o los numeros)
    {
        auto tapK = [&] (int port, int bit, double hold = 0.08) { m.buttons[(size_t) port] |= uint8_t (1 << bit); run (hold); m.buttons[(size_t) port] &= uint8_t (~(1 << bit)); run (0.25); };
        tapK (2, 5);
        std::printf ("  TEMPO: [%s]\n", m.displayText().c_str());
        for (int i = 0; i < 5; ++i) tapK (1, 3);
        std::printf ("  > x5: [%s]\n", m.displayText().c_str());
        tapK (1, 3, 1.5);
        std::printf ("  > sostenido: [%s]\n", m.displayText().c_str());
        tapK (0, 0); tapK (1, 0); tapK (0, 0);
        std::printf ("  2,0,2: [%s]\n", m.displayText().c_str());
        tapK (2, 5);
        std::printf ("  TEMPO otra vez: [%s]\n", m.displayText().c_str());
        tapK (2, 4);
        std::printf ("  PLAY: [%s]\n", m.displayText().c_str());
        tapK (2, 5);
        std::printf ("  TEMPO tocando: [%s]\n", m.displayText().c_str());
        for (int i = 0; i < 5; ++i) tapK (1, 2);
        std::printf ("  < x5 tocando: [%s]\n", m.displayText().c_str());
        tapK (2, 5); tapK (2, 4);
        std::printf ("  STOP: [%s]\n", m.displayText().c_str());
    }
    std::printf ("%s\n", failures == 0 ? "TODO BIEN" : "HAY FALLOS");
    return failures == 0 ? 0 : 1;
}
