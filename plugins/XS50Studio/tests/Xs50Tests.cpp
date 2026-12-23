// Pruebas del XS-50 (motor LA). Sin las ROM del usuario (XS50_ROMS) las pruebas de PCM se saltan.
#include "core/D50Synth.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace xs50;

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s %s\n", ok ? "OK  " : "FALLO", what); if (! ok) ++failures; }

static std::vector<uint8_t> readFile (const fs::path& p)
{
    std::ifstream f (p, std::ios::binary);
    return std::vector<uint8_t> ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
}

static double measureHz (const std::vector<float>& x, double sr)
{
    // cruces por cero ascendentes con interpolacion
    std::vector<double> z;
    for (size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) z.push_back ((double) (i - 1) + x[i - 1] / (x[i - 1] - x[i]));
    if (z.size() < 3) return 0.0;
    return sr * (double) (z.size() - 1) / (z.back() - z.front());
}

static std::vector<float> renderNote (Synth& s, int key, double secs, double sr)
{
    s.noteOn (1, key, 100);
    std::vector<float> l ((size_t) (secs * sr)), r (l.size());
    s.render (l.data(), r.data(), (int) l.size());
    s.noteOff (1, key);
    std::vector<float> tail ((size_t) (sr * 2)), tr (tail.size());
    s.render (tail.data(), tr.data(), (int) tail.size());
    return l;
}

int main()
{
    const double sr = 44100.0;
    // 1) sintesis pura: A4 = 440 Hz con un parcial cuadrado sin efectos
    {
        Synth s;
        s.prepare (sr);
        auto bank = factoryBank();
        check (bank.size() == 64, "banco propio de 64 patches");
        Patch p = bank[56];   // lider sierra
        p.at (PATCH, pc::keyMode) = 0;
        p.at (UCOM, tc::structure) = 0;
        p.at (UCOM, tc::partialMute) = 2;          // solo el parcial 1
        p.at (UP1, pp::waveform) = 0; p.at (UP1, pp::pw) = 0; p.at (UP1, pp::pwLfoDepth) = 0;
        p.at (UP1, pp::tvfFreq) = 100; p.at (UP1, pp::tvfEnvDepth) = 0;
        p.at (UCOM, tc::chorusBalance) = 0; p.at (PATCH, pc::reverbBalance) = 0;
        s.setPatch (p);
        auto x = renderNote (s, 69, 1.0, sr);
        std::vector<float> mid (x.begin() + 4410, x.end());
        const double hz = measureHz (mid, sr);
        std::printf ("  A4 sintetico: %.2f Hz\n", hz);
        check (std::abs (hz - 440.0) < 1.0, "afinacion del parcial de sintesis (A4 = 440 Hz)");
        // nombre y sysex ida y vuelta
        std::string info;
        auto syx = buildBankSysex (bank);
        auto back = parseSysex (syx, info);
        check (back.size() == 64 && back[3].d == bank[3].d, "banco .syx: guardar y volver a leer (64 patches iguales)");
        std::printf ("  nombre del patch 1: [%s]\n", bank[0].name().c_str());
        check (bank[0].name().rfind ("Cristal Digital", 0) == 0, "nombres con el juego de letras del D-50");
    }
    // 2) PCM de las ROM del usuario
    const char* romDir = std::getenv ("XS50_ROMS");
    if (romDir == nullptr) { std::printf ("(sin XS50_ROMS: se saltan las pruebas de PCM)\n%s\n", failures ? "HAY FALLOS" : "TODO BIEN"); return failures ? 1 : 0; }
    std::vector<uint8_t> a, b, prog;
    for (auto& e : fs::directory_iterator (romDir))
    {
        const auto n = e.path().filename().string();
        const auto sz = e.file_size();
        if (n.find ("IC30") != std::string::npos || n.find ("-A-") != std::string::npos) a = readFile (e.path());
        else if (n.find ("IC29") != std::string::npos || n.find ("-B-") != std::string::npos) b = readFile (e.path());
        else if (sz == 65536 && n.find ("1.06") != std::string::npos) prog = readFile (e.path());
    }
    PcmRom rom;
    std::string err;
    check (rom.loadPcm (a, b, err), ("ROM de PCM " + err).c_str());
    check (rom.loadProgram (prog, err), ("sistema: tabla de los 100 sonidos " + err).c_str());
    std::printf ("  %s; sonido 1 = %s, 49 = %s (inicio %u, %s), 76 = %s\n", rom.version.c_str(), rom.wave (0).name.c_str(), rom.wave (48).name.c_str(),
                 rom.wave (48).start, rom.wave (48).loop ? "bucle" : "una vez", rom.wave (75).name.c_str());
    Synth s;
    s.setRom (&rom);
    s.prepare (sr);
    // organo en bucle (PCM) a A4: el bucle "Horgan" debe sonar en la nota
    {
        Patch p = factoryBank()[58];
        p.at (UCOM, tc::structure) = 5; p.at (UCOM, tc::partialMute) = 2;
        p.at (UP1, pp::pcmWave) = 48; p.at (UP1, pp::coarse) = 36;
        p.at (UCOM, tc::chorusBalance) = 0; p.at (PATCH, pc::reverbBalance) = 0;
        s.setPatch (p);
        auto x = renderNote (s, 69, 1.0, sr);
        std::vector<float> mid (x.begin() + 8820, x.end());
        // frecuencia por autocorrelacion
        int best = 0; double bv = -1e9;
        for (int lag = 40; lag < 400; ++lag)
        {
            double acc = 0;
            for (size_t i = 0; i + (size_t) lag < 8000; ++i) acc += mid[i] * mid[i + (size_t) lag];
            if (acc > bv) { bv = acc; best = lag; }
        }
        std::printf ("  PCM Horgan a A4: periodo %d muestras = %.1f Hz\n", best, sr / best);
        check (std::abs (sr / best - 440.0) < 15.0 || std::abs (sr / best - 220.0) < 8.0 || std::abs (sr / best - 880.0) < 30.0, "PCM afinado con la tecla");
    }
    // todo el banco suena sin errores
    {
        int silent = 0, bad = 0;
        auto bank = factoryBank();
        for (size_t i = 0; i < bank.size(); ++i)
        {
            s.panic();
            s.setPatch (bank[i]);
            s.noteOn (1, 60, 100); s.noteOn (1, 64, 90); s.noteOn (1, 67, 80);
            std::vector<float> l ((size_t) sr), r (l.size());
            s.render (l.data(), r.data(), (int) l.size());
            float peak = 0; bool nan = false;
            for (float v : l) { peak = std::max (peak, std::abs (v)); if (! std::isfinite (v)) nan = true; }
            if (peak < 0.01f) { ++silent; std::printf ("  silencio: %zu %s\n", i + 1, bank[i].name().c_str()); }
            if (nan || peak > 4.0f) { ++bad; std::printf ("  raro: %zu %s pico %.2f\n", i + 1, bank[i].name().c_str(), peak); }
            s.allNotesOff();
        }
        check (silent == 0 && bad == 0, "los 64 patches suenan (sin silencios, saturaciones ni NaN)");
    }
    // demo WAV para escuchar (opcional)
    if (const char* demo = std::getenv ("XS50_DEMO"))
    {
        auto bank = factoryBank();
        std::vector<float> all;
        for (int i : { 0, 8, 16, 24, 32, 40, 48, 56 })
        {
            s.panic(); s.setPatch (bank[(size_t) i]);
            for (int k : { 48, 55, 60, 64 }) s.noteOn (1, k, 100);
            std::vector<float> l ((size_t) (sr * 2.5)), r (l.size());
            s.render (l.data(), r.data(), (int) l.size());
            s.allNotesOff();
            std::vector<float> l2 ((size_t) sr), r2 (l2.size());
            s.render (l2.data(), r2.data(), (int) l2.size());
            all.insert (all.end(), l.begin(), l.end()); all.insert (all.end(), l2.begin(), l2.end());
        }
        std::ofstream f (demo, std::ios::binary);
        auto w32 = [&] (uint32_t v) { f.write ((const char*) &v, 4); };
        auto w16 = [&] (uint16_t v) { f.write ((const char*) &v, 2); };
        f.write ("RIFF", 4); w32 (36 + (uint32_t) all.size() * 2); f.write ("WAVEfmt ", 8); w32 (16); w16 (1); w16 (1); w32 (44100); w32 (88200); w16 (2); w16 (16);
        f.write ("data", 4); w32 ((uint32_t) all.size() * 2);
        for (float v : all) w16 ((uint16_t) (int16_t) std::clamp (v * 32767.0f, -32768.0f, 32767.0f));
    }
    std::printf ("%s\n", failures ? "HAY FALLOS" : "TODO BIEN");
    return failures ? 1 : 0;
}
