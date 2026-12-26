// Une los bytes que salen por el MIDI OUT de una maquina en mensajes enteros (con running status; los SysEx y el active sensing se dejan fuera).
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>

namespace xstudio
{
class MidiBytes
{
public:
    void push (uint8_t b, juce::MidiBuffer& out, int at)
    {
        if (b >= 0xf8) { if (b != 0xfe) out.addEvent (&b, 1, at); return; }
        if (b & 0x80) { sysex = b == 0xf0; m[0] = b; n = 1; return; }
        if (sysex || n == 0) return;
        m[n++] = b; const int need = (m[0] & 0xe0) == 0xc0 || m[0] == 0xf1 || m[0] == 0xf3 ? 2 : 3;
        if (n >= need) { out.addEvent (m, need, at); n = m[0] < 0xf0 ? 1 : 0; }
    }
private:
    uint8_t m[3] {}; int n = 0; bool sysex = false;
};
// Sonido que entra a la maquina para samplear: se escribe a la frecuencia del programa y se lee a la de la maquina, los dos en el hilo de audio.
class SampleInput
{
public:
    void write (const float* l, const float* r, int count) { for (int i = 0; i < count; ++i) { ring[(size_t) (w & mask)] = 0.5f * (l[i] + r[i]); ++w; } if (count > 0) idle = 0; }
    float read (double hostRate, double machineRate)
    {
        if (++idle > (int) machineRate / 4) return 0;      // nadie manda nada
        const double lag = (double) w - pos; if (lag < 4 || lag > 12000) pos = (double) w - 1024;
        const auto i = (juce::int64) pos; const auto t = (float) (pos - (double) i); auto at = [&] (juce::int64 k) { return k < 0 || k >= w ? 0.0f : ring[(size_t) (k & mask)]; };
        const float a = at (i - 1), b = at (i), c = at (i + 1), d = at (i + 2); pos += hostRate / machineRate;
        return b + 0.5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
    }
private:
    static constexpr juce::int64 mask = 32767; std::vector<float> ring = std::vector<float> (32768); juce::int64 w = 0; double pos = 0; int idle = 1 << 30;
};
}
