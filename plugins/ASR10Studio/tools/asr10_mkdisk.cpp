// Prueba de DiskBuilder: asr10_mkdisk hi.bin lo.bin os.img salida.img a.wav [b.wav ...] (WAV PCM 16 bits)
#include "core/DiskBuilder.h"
#include "core/Asr10Machine.h"
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
using namespace asr10;
static std::vector<uint8_t> rd (const char* p) { std::ifstream f (p, std::ios::binary); return { std::istreambuf_iterator<char> (f), {} }; }
int main (int argc, char** argv)
{
    if (argc < 6) { std::puts ("uso: hi lo os out wav..."); return 1; }
    std::vector<DiskBuilder::Sound> snds;
    for (int a = 5; a < argc; ++a)
    {
        auto w = rd (argv[a]);
        DiskBuilder::Sound s; s.name = argv[a];
        size_t p = 12; int ch = 1, bits = 16; uint32_t rate = 44100;
        while (p + 8 <= w.size())
        {
            uint32_t len; std::memcpy (&len, &w[p + 4], 4);
            if (! std::memcmp (&w[p], "fmt ", 4)) { ch = w[p + 10]; std::memcpy (&rate, &w[p + 12], 4); bits = w[p + 22]; }
            if (! std::memcmp (&w[p], "data", 4))
            {
                for (size_t i = p + 8; i + 2 * ch <= p + 8 + len && i + 2 * ch <= w.size(); i += 2 * (size_t) ch)
                { float v = 0; for (int c = 0; c < ch; ++c) { int16_t x; std::memcpy (&x, &w[i + 2 * (size_t) c], 2); v += x / 32768.0f; } s.mono.push_back (v / ch); }
                break;
            }
            p += 8 + len + (len & 1);
        }
        (void) bits; s.rate = rate;
        std::printf ("%s: %zu muestras a %u Hz\n", argv[a], s.mono.size(), rate);
        snds.push_back (std::move (s));
    }
    std::vector<uint8_t> img; std::string rep;
    const bool ok = DiskBuilder::build (rd (argv[1]), rd (argv[2]), rd (argv[3]), snds, img, rep,
        [] (const std::string& t, double f) { std::printf ("== %3.0f%% %s\n", f * 100, t.c_str()); std::fflush (stdout); return true; },
        [] (const std::string& t) { std::printf ("   %s\n", t.c_str()); std::fflush (stdout); });
    std::printf ("%s: %s\n", ok ? "OK" : "ERROR", rep.c_str());
    if (ok) { std::ofstream o (argv[4], std::ios::binary); o.write ((const char*) img.data(), (std::streamsize) img.size()); }
    if (ok && std::getenv ("ASR10_VERIFY"))
    {
        Asr10Machine m; std::string e;
        m.loadRoms (rd (argv[1]), rd (argv[2]), e); m.reset();
        auto run = [&] (int ms) { for (int i = 0; i < ms; ++i) { m.run (16000); float l[256], r[256]; while (m.readAudio (l, r, 256) > 0) {} } };
        auto scr = [&] { auto s = m.kpc.screenText(); return s.substr (0, s.find ('\n')); };
        auto press = [&] (int c) { m.kpc.button (c, true); run (150); m.kpc.button (c, false); run (900); std::printf ("   [%s]\n", scr().c_str()); };
        run (2600); m.fdc.disk.loadBytes (rd (argv[3]), e, "OS");
        for (int t = 0; t < 120 && scr().find ("FILE") == std::string::npos; ++t) run (1000);
        std::printf ("arranque: [%s]\n", scr().c_str());
        m.fdc.disk.eject(); run (500); m.fdc.disk.loadBytes (img, e, "DISK"); run (1500);
        press (0x1a); press (0x1a);
        for (int k = 0; k < 4; ++k) press (0x0a);
        press (0x0b); press (0x0b); press (0x0b); press (0x0b);
        press (0x23); press (0x02); run (3000); std::printf ("cargado: [%s]\n", scr().c_str());
        press (0x02);
        m.kpc.key (60, 100); run (200);
        std::vector<float> buf;
        for (int t = 0; t < 400; ++t) { m.run (16000); float l[512], r[512]; int g = m.readAudio (l, r, 512); buf.insert (buf.end(), l, l + g); }
        m.kpc.key (60, 0);
        double best = 0; int lag = 0; const int n = std::min ((int) buf.size() - 400, 8000);
        for (int L = 20; L < 400 && n > 0; ++L) { double a = 0; for (int i = 0; i < n; ++i) a += buf[(size_t) i] * buf[(size_t) (i + L)]; if (a > best) { best = a; lag = L; } }
        float pk = 0; for (float v : buf) pk = std::max (pk, std::fabs (v));
        std::printf ("tocado Do4: pico %.3f, %.1f Hz (rate %d)\n", pk, lag ? m.audioRate() / (double) lag : 0.0, (int) m.audioRate());
    }
    return ok ? 0 : 2;
}
// (verificacion: ASR10_VERIFY=1 -> carga el disco hecho en una maquina nueva y toca el instrumento 1)
