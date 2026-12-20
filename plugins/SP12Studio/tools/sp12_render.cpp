// Renderiza audio: inicializa la memoria (Set-up 23, 12, YES), toca pads y guarda un WAV mono de la mezcla.
#include "core/Sp12Machine.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
static std::vector<uint8_t> load (const char* p) { std::ifstream f (p, std::ios::binary); return std::vector<uint8_t> ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>()); }
int main (int argc, char** argv)
{
    sp12::Sp12Machine m; m.loadRoms (load (argv[1]), load (argv[2]));
    const std::string d (argv[3]);
    std::vector<uint8_t> ms[4] = { load ((d + "/SP12MS1.bin").c_str()), load ((d + "/SP12MS2.bin").c_str()), load ((d + "/SP12MS3.bin").c_str()), load ((d + "/SP12MS4.bin").c_str()) };
    std::vector<uint8_t> ls[2] = { load ((d + "/SP12LS12.bin").c_str()), load ((d + "/SP12LS34.bin").c_str()) };
    m.loadSoundRoms (ms, ls);
    m.sliders.fill (220);
    m.reset();
    std::vector<float> mix;
    std::vector<float> chPeak (8, 0.0f);
    bool rec = false;
    auto run = [&] (double s) { float ch[8]; for (int i = 0; i < (int) (s * 27500); ++i) { m.step (ch); float x = 0; for (int c = 0; c < 8; ++c) { x += ch[c]; if (rec) chPeak[c] = std::max (chPeak[c], std::abs (ch[c])); } if (rec) mix.push_back (x * 0.5f); } };
    auto press = [&] (int r, int b) { m.keyRows[r] |= uint8_t (1 << b); run (0.08); m.keyRows[r] &= uint8_t (~(1 << b)); run (0.1); };
    run (2.6);
    std::stringstream ss (argv[4]); std::string q;
    while (std::getline (ss, q, ';'))
    {
        if (q == "rec") { rec = true; continue; }
        if (q[0] == 'w') { run (std::atof (q.c_str() + 1)); continue; }
        if (q[0] == 'm') { int note = std::atoi (q.c_str() + 1); m.sio.receive (0, 0x90); m.sio.receive (0, (uint8_t) note); m.sio.receive (0, 100); run (0.05); m.sio.receive (0, 0x80); m.sio.receive (0, (uint8_t) note); m.sio.receive (0, 0); continue; }
        press (q[0] - '0', q[2] - '0');
    }
    std::printf ("[%s|%s]\n", m.lcd.line (0).c_str(), m.lcd.line (1).c_str());
    for (int c = 0; c < 8; ++c) std::printf ("canal %d pico %.3f\n", c + 1, chPeak[(size_t) c]);
    // WAV 16 bits mono 27500 Hz
    std::ofstream o (argv[5], std::ios::binary);
    auto u32 = [&] (uint32_t v) { o.write ((const char*) &v, 4); }; auto u16 = [&] (uint16_t v) { o.write ((const char*) &v, 2); };
    o.write ("RIFF", 4); u32 (36 + (uint32_t) mix.size() * 2); o.write ("WAVEfmt ", 8); u32 (16); u16 (1); u16 (1); u32 (27500); u32 (55000); u16 (2); u16 (16);
    o.write ("data", 4); u32 ((uint32_t) mix.size() * 2);
    for (float x : mix) { int v = (int) std::lround (std::max (-1.0f, std::min (1.0f, x)) * 32767); u16 ((uint16_t) (int16_t) v); }
}
