// Pone un sonido de la libreria en un instrumento de la XS-10 con la maquina en marcha: lo samplea su propio sistema, con las teclas de su panel, y el sonido entra por la entrada.
#pragma once
#include "gui/Asr10Host.h"

namespace asr10
{
class InstrumentSampler final : private juce::Thread
{
public:
    InstrumentSampler (Asr10Host& a, int instrument, std::vector<float> d, double r, juce::String n) : Thread ("Sonido a la XS-10"), h (a), number (juce::jlimit (0, 7, instrument)), data (std::move (d)), rate (r), name (std::move (n)) { startThread(); }
    ~InstrumentSampler() override { stopThread (4000); h.feedLibrary ({}, 0); }
    bool busy() const { return isThreadRunning(); }
private:
    Asr10Host& h; int number; std::vector<float> data; double rate; juce::String name;
    juce::String screen() const { return juce::String (h.panel().screenText()).upToFirstOccurrenceOf ("\n", false, false).trim(); }
    void press (int c, int settle = 260) { if (threadShouldExit()) return; h.button (c, true); wait (110); h.button (c, false); wait (settle); }
    bool until (const char* s, int ms) { for (int t = 0; t < ms && ! threadShouldExit(); t += 20) { if (screen().contains (s)) return true; wait (20); } return false; }
    void run() override
    {
        static constexpr int track[8] = { 0x02, 0x08, 0x0e, 0x14, 0x04, 0x22, 0x1c, 0x16 }; h.setNews ("Poniendo " + name + " en el instrumento " + juce::String (number + 1) + "...");
        if (! h.isRunning()) { h.setNews ("Enciende la XS-10 (POWER) primero"); return; } press (0x21); press (0x20); press (track[number], 700);
        if (screen().contains ("WS="))      // ya tenia un sonido: se quita
        {
            press (0x21); press (0x06); press (0x0f); for (int i = 0; i < 12 && ! screen().contains ("DELETE INSTRUMENT"); ++i) press (0x0a); if (! screen().contains ("DELETE INSTRUMENT")) { fail(); return; }
            press (0x23, 500); if (! screen().startsWith ("DELETE")) { fail(); return; } press (0x23, 300); if (! until ("COMPLETED", 5000)) { fail(); return; } wait (1300); press (0x21); press (0x20); press (track[number], 700);
        }
        if (! screen().contains ("WAIT")) press (0x23, 300); if (! until ("WAIT", 4000)) { fail(); return; }
        float top = 0.0001f; for (float x : data) top = juce::jmax (top, std::abs (x)); for (float& x : data) x *= 0.7f / top; data.insert (data.begin(), (size_t) (rate * 0.05), 0.0f); data.insert (data.end(), (size_t) (rate * 0.15), 0.0f);
        const int ms = (int) (1000 * (double) data.size() / rate); h.feedLibrary (std::move (data), rate); wait (ms + 120); press (0x23, 200); if (! until ("ROOT KEY", 5000)) { fail(); return; } press (0x23, 900); press (0x21);
        h.setNews (name + " esta en el instrumento " + juce::String (number + 1) + ": tocalo en el teclado (Do central = tono original)");
    }
    void fail() { h.setNews ("La XS-10 no pudo samplearlo: su pantalla dice " + screen() + ". Pulsa CANCEL y prueba otra vez"); press (0x21); }
};
}
