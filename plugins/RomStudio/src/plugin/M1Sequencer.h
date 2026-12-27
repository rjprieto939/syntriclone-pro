// El secuenciador de 8 pistas de la M1, llevado desde fuera con sus propias teclas: prepara una pista que toque otra maquina (STATUS=EXT en su canal MIDI),
// vuelve a una pista suya, y graba, toca o para. Lee su pantalla en cada paso.
#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <functional>

class M1Sequencer final : private juce::Thread
{
public:
    enum { Stop = 0, Play = -1, Record = -2, Overdub = -3, Own = -4 };      // en vez del canal
    std::function<juce::String (int)> text; std::function<void (int, int, bool)> key; std::function<int()> mode; std::function<bool()> ready, running; std::function<void (juce::String)> tell; std::atomic<int>& channel;      // el canal de la pista activa (0: suena la propia M1)
    M1Sequencer (std::atomic<int>& c, int wanted) : Thread ("Secuenciador M1"), channel (c), want (wanted) {}
    ~M1Sequencer() override { stopThread (4000); }
    void go() { startThread(); } bool busy() const { return isThreadRunning(); }
private:
    int want; static constexpr int cursor[8][2] = { { 2, 2 }, { 2, 3 }, { 2, 4 }, { 2, 5 }, { 6, 0 }, { 6, 1 }, { 6, 2 }, { 6, 3 } };
    void press (int row, int bit, int times = 1) { for (; times > 0 && ! threadShouldExit(); --times) { key (row, bit, true); wait (60); key (row, bit, false); wait (120); } }
    bool page (const char* name, bool forward) { for (int i = 0; i < 12 && ! threadShouldExit(); ++i) { if (text (0).contains (name) || text (1).startsWith (name)) return true; press (6, forward ? 5 : 4); } return false; }
    juce::StringArray tokens() const { auto t = juce::StringArray::fromTokens (text (1).trim(), " ", ""); t.removeEmptyStrings(); return t; }
    bool home() { if (mode() != 2) { press (1, 4); wait (600); } return mode() == 2 && page ("R/P", false); }
    bool track (int n) { press (cursor[2][0], cursor[2][1]); for (int i = 0; i < 16 && ! threadShouldExit(); ++i) { const int now = text (1).fromFirstOccurrenceOf ("Tr", false, false).substring (0, 1).getIntValue(); if (now == n) return true; press (2, now < n ? 0 : 1); } return false; }
    void run() override
    {
        for (int i = 0; i < 1800 && ! ready(); ++i) if (wait (100); threadShouldExit()) return;
        if (want == Stop) { if (running()) press (3, 3); return; } if (want == Play) { if (! home()) return; if (! running()) { press (3, 4); press (3, 3); } return; }
        if (want == Record || want == Overdub) { if (! home()) return; if (running()) { press (3, 3); wait (300); } press (3, 4); press (3, 2); press (3, 3); wait (400); tell (text (1).contains ("Memory Full") ? "La memoria de canciones de la M1 esta llena: borra una (SEQ, pagina ERASE SONG) para seguir grabando" : "M1: graba en su pista tras 2 compases de cuenta. PARAR para terminar"); return; }
        if (running()) { tell ("Para la M1 antes de cambiar de pista"); return; } channel = 0; if (! home()) { fail(); return; }
        if (want == Own) { tell (track (1) ? "M1: pista 1, con sus sonidos" : "M1: elige la pista en su pantalla"); return; }
        if (! page ("MIDI CH", true)) { fail(); return; } const auto ch = tokens(); if (! page ("TRACK STATUS", false)) { fail(); return; } const auto st = tokens(); if (ch.size() < 8 || st.size() < 8) { fail(); return; }
        int n = 0; for (int i = 1; i < 8; ++i) if (ch[i].getIntValue() == want) n = i;      // la que ya esta en ese canal: si no, sonaria ella tambien
        for (int i = 1; i < 8; ++i) if (ch[i].getIntValue() == want && i != n && st[i] != "EXT") { press (cursor[i][0], cursor[i][1]); for (int k = 0; k < 6 && tokens()[i] != "EXT"; ++k) press (2, 1); }
        if (n == 0) for (int i = 7; i > 0 && n == 0; --i) if (st[i] != "EXT") n = i; if (n == 0) { tell ("Las pistas de la M1 ya tocan otras maquinas"); return; }
        press (cursor[n][0], cursor[n][1]); for (int i = 0; i < 6 && tokens()[n] != "EXT"; ++i) press (2, 1); if (! page ("MIDI CH", true)) { fail(); return; } press (cursor[n][0], cursor[n][1]); for (int i = 0; i < 20 && tokens()[n].getIntValue() != want && ! threadShouldExit(); ++i) press (2, tokens()[n].getIntValue() < want ? 0 : 1);
        const bool ok = tokens()[n].getIntValue() == want;
        // lo que entra por MIDI en el canal de la pista tambien lo toca la M1: con su volumen a cero solo suena la otra maquina
        if (! page ("TRACK VOLUME", false)) { fail(); return; } press (cursor[n][0], cursor[n][1]); if (tokens()[n].getIntValue() > 0) { tell ("M1: preparando la pista " + juce::String (n + 1) + "..."); key (2, 1, true); for (int k = 0; k < 600 && tokens()[n].getIntValue() > 0 && ! threadShouldExit(); ++k) wait (20); key (2, 1, false); wait (120); }
        if (! home() || ! track (n + 1) || ! ok) { fail(); return; } channel = want; tell ("M1: pista " + juce::String (n + 1) + " lista por el canal " + juce::String (want) + ". Pulsa GRABAR (2 compases de cuenta) y toca");
    }
    void fail() { tell ("No pude preparar la pista de la M1: vuelve a su pantalla SEQ y prueba otra vez"); }
};
