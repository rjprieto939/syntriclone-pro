// Los dos efectos digitales de la M1 (33 tipos), con los parametros que guarda su sistema en cada programa. Su chip lleva un programa propio que nadie ha descifrado:
// aqui cada tipo se hace con su proceso equivalente.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace rom90
{
class M1Fx
{
public:
    explicit M1Fx (float sampleRate); void set (const uint8_t* block);      // 25 bytes: tipos, balances, salidas C y D, conexion y 8 parametros de cada efecto
    void process (float* ab, const float* cd);                              // entra A/B y C/D, sale en ab
private:
    struct Line { std::vector<float> d; int at = 0; void size (int n) { d.assign (size_t (n), 0); at = 0; } void push (float v) { d[size_t (at)] = v; if (++at >= int (d.size())) at = 0; } float tap (int n) const { int i = at - 1 - n; while (i < 0) i += int (d.size()); return d[size_t (i)]; } float tap (float n) const { const int i = int (n); const float f = n - float (i); return tap (i) + (tap (i + 1) - tap (i)) * f; } };
    struct Unit
    {
        int type = -1; float wet[2] {}, dry[2] { 1, 1 }; uint8_t p[8] {}; Line in[2], comb[8], all[2][2], er; float damp[8] {}, fb[8] {}, lp[2] {}, eqLo[2] {}, eqHi[2] {}, gLo = 1, gHi = 1, phase = 0, step = 0, depth = 0, feedback = 0, time[2] {}, dampK = 0, pre = 0, early = 0, rev = 0, drive = 0, ap[2][6] {}, hold[2] {}; int kind = 0, second = 0;
        void prepare (float sr); void set (int t, int l, int r, const uint8_t* q, float sr); void run (float& l, float& r, float sr); void reverb (float x, float* o); void modulate (int k, const float* i, float* o, float sr);
    } unit[2];
    float rate; bool serial = true; float outC = 0, outD = 0; std::array<uint8_t, 25> last {};
};
}
