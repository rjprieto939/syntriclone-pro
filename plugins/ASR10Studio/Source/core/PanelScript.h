#pragma once
// Guiones de panel para probar funciones del sistema operativo real (los usan asr10_functest y Asr10Tests).
// Tokens separados por ';':
//   XX        pulsar el boton XX (hex)          s=TEXTO   flecha arriba hasta ver TEXTO
//   w=TEXTO   esperar a ver TEXTO (hasta 120 s)  r=MS      dejar correr MS
//   k=NOTA,MS tocar una nota                     p=NOTA    tocar y medir la altura
//   c=TEXTO   la pantalla lo tiene               !=TEXTO   la pantalla NO lo tiene
//   h=XX,MS   mantener el boton XX               n=NOMBRE  escribir un nombre en NAME=
//   x=AA,BB   mantener AA y pulsar BB (RECORD+PLAY)        dn=XX / up=XX  bajar / subir un boton
//   a=T[,MS]  boton Audio Track A (0) o B (1)    L         luces de las Audio Tracks
//   i=HZ      seno en la entrada (0 = nada)      C=l|r     canal que se mide
//   o=MS[,HZ] mide la salida (nivel, altura y amplitud del tono HZ)
//   F=HZ / R=RMS / Q=RMS / G=AMP / g=AMP   comprobaciones de la ultima medida
//   M         marca del MIDI OUT                 N=MIN     notas desde la marca    T=BPM  tempo del reloj MIDI
//   S V B I P=MS D=MS W=ARCHIVO E=1|0          depuracion (pantalla, voces, SCC, interrupciones, PC, accesos, DRAM)
#include "core/PanelDriver.h"
#include "m68k.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <vector>

extern bool g_esLog;

namespace asr10
{
    constexpr double kPi = 3.14159265358979323846;

    struct PanelScript
    {
        PanelDriver& d;
        std::function<void (bool, const std::string&)> check;
        bool verbose = true;   // imprimir medidas y depuracion
        std::vector<std::pair<uint8_t, uint64_t>> midi;
        size_t mark = 0;
        double lastRms = 0, lastHz = 0, lastTone = 0, lastPk = 0, lastDur = 0, segFirst = 0, segLast = 0;
        DiskBuilder::Sound sine;
        std::vector<uint8_t> osImage;   // para RB (reiniciar como con POWER)

        PanelScript (PanelDriver& drv, std::function<void (bool, const std::string&)> chk, bool midiLoop = false) : d (drv), check (std::move (chk))
        {
            auto& m = d.m;
            m.onMidiOut = [this, &m, midiLoop] (uint8_t b, uint64_t c) { if (b != 0xFE) midi.push_back ({ b, c }); if (midiLoop) m.midiIn (&b, 1); };
        }
        ~PanelScript() { d.m.onMidiOut = nullptr; d.feed = nullptr; d.capture = nullptr; }

    static void typeNameOnScreen (PanelDriver& d, std::string name)
    {
        const auto at = d.screen().find ('=');
        const size_t base = at == std::string::npos ? 5 : at + 1;
        name.resize (12, ' ');
        for (size_t k = 0; k < name.size(); ++k)
        {
            const size_t col = base + k;
            auto cur = [&] { const auto s = d.screen(); return col < s.size() ? s[col] : ' '; };
            int dir = (name[k] == ' ' || cur() > name[k]) ? 0x0b : 0x0a;
            for (int tries = 0; cur() != name[k] && tries < 2; ++tries)
            {
                for (int n = 0; n < 70 && cur() != name[k]; ++n) { d.m.kpc.button (dir, true); d.runMs (40); d.m.kpc.button (dir, false); d.runMs (60); }
                dir = dir == 0x0a ? 0x0b : 0x0a;
            }
            d.m.kpc.button (0x11, true); d.runMs (150); d.m.kpc.button (0x11, false); d.runMs (300);
        }
    }
    
        void run (const std::string& seq)
        {
            auto& m = d.m;
        auto noteOns = [this] (size_t from) {
            std::vector<std::pair<int, uint64_t>> on; uint8_t st = 0; int nd = 0; uint8_t d0 = 0; uint64_t tc = 0;
            for (size_t i = from; i < midi.size(); ++i)
            {
                const auto b = midi[i].first;
                if (b >= 0xF8) continue;
                if (b & 0x80) { st = b; nd = 0; continue; }
                if ((st & 0xF0) == 0xC0 || (st & 0xF0) == 0xD0) continue;
                if (nd == 0) { d0 = b; tc = midi[i].second; nd = 1; continue; }
                nd = 0;
                if ((st & 0xF0) == 0x90 && b > 0) on.push_back ({ (st & 0x0F) * 128 + d0, tc });
            }
            return on;
        };
            size_t p = 0;
            while (p < seq.size())
            {
                size_t c = seq.find (';', p); if (c == std::string::npos) c = seq.size();
                const std::string t = seq.substr (p, c - p); p = c + 1;
                if (t.empty()) continue;
                const auto eq = t.find ('=');
                const std::string op = eq == std::string::npos ? (t == "L" || t == "M" || t == "V" || t == "S" || t == "B" || t == "I" || t == "RB" ? t : std::string()) : t.substr (0, eq), arg = eq == std::string::npos ? t : t.substr (eq + 1);
                if (op.empty()) d.press ((int) std::strtol (t.c_str(), nullptr, 16), t.c_str());
                else if (op == "s") { const bool ok = d.scrollTo (arg, 30); d.note ("scroll " + arg + (ok ? "" : " NO ENCONTRADO")); check (ok, "buscar " + arg + " [" + d.screen() + "]"); }
                else if (op == "e")   // e=TEXTO: contesta ENTER a cada pregunta hasta ver TEXTO
                {
                    // ENTER solo cuando la pantalla pregunta algo (un "=" o un "?"); si esta trabajando, se espera
                    bool ok = d.screen().find (arg) != std::string::npos;
                    for (int k = 0; k < 120 && ! ok; ++k)
                    {
                        const auto sc = d.screen();
                        const bool asks = sc.find ('=') != std::string::npos || sc.find ('?') != std::string::npos || sc.find ("ENTER") != std::string::npos;
                        if (asks) d.press (0x23);
                        ok = d.waitFor ({ arg }, asks ? 800 : 1500);
                    }
                    d.note ("enter hasta " + arg + (ok ? "" : " NO LLEGA"));
                    check (ok, "ENTER hasta " + arg + " [" + d.screen() + "]");
                }
                else if (op == "et")  // et=TEXTO: como e=, pero imprime cada pantalla distinta (para documentar)
                {
                    std::string last;
                    bool ok = d.screen().find (arg) != std::string::npos;
                    for (int k = 0; k < 60 && ! ok; ++k)
                    {
                        const auto sc = d.screen();
                        if (sc != last) { std::printf ("      | %s\n", sc.c_str()); last = sc; }
                        const bool asks = sc.find ('=') != std::string::npos || sc.find ('?') != std::string::npos || sc.find ("ENTER") != std::string::npos;
                        if (asks) d.press (0x23);
                        ok = d.waitFor ({ arg }, asks ? 800 : 1500);
                    }
                    std::printf ("      | %s\n", d.screen().c_str());
                }
                else if (op == "w") { const bool ok = d.waitFor ({ arg }, 120000); d.note ("espera " + arg + (ok ? "" : " TIEMPO AGOTADO")); check (ok, "espera " + arg + " [" + d.screen() + "]"); }
                else if (op == "r") d.runMs (std::atof (arg.c_str()));
                else if (op == "k") { const int n = std::atoi (arg.c_str()); const auto cm = arg.find (','); d.key (n, cm == std::string::npos ? 300 : std::atof (arg.c_str() + cm + 1)); d.runMs (200); d.note ("tecla " + arg); }
                else if (op == "p") { float pk = 0; const double f = d.playPitch (std::atoi (arg.c_str()), 30, 3000, &pk); say ("   altura nota %s: %.2f Hz pico %.3f\n", arg.c_str(), f, pk); }
                else if (op == "c") check (d.screen().find (arg) != std::string::npos, "pantalla contiene " + arg + " [" + d.screen() + "]");
                else if (op == "!") check (d.screen().find (arg) == std::string::npos, "pantalla sin " + arg + " [" + d.screen() + "]");
                else if (op == "h") { const int code = (int) std::strtol (arg.c_str(), nullptr, 16); const auto cm = arg.find (','); m.kpc.button (code, true); d.runMs (std::atof (arg.c_str() + cm + 1)); m.kpc.button (code, false); d.runMs (300); d.note ("mantener " + arg); }
                else if (op == "a")   // a=PISTA,MS: mantener Audio Track A (0) o B (1)
                {
                    const int t = std::atoi (arg.c_str()); const auto cm = arg.find (',');
                    m.audioTrackButton (t, true); d.runMs (cm == std::string::npos ? 150 : std::atof (arg.c_str() + cm + 1));
                    m.audioTrackButton (t, false); d.runMs (500); d.note (std::string ("audio track ") + (t ? "B" : "A"));
                }
                else if (op == "L")   // luces de las pistas de audio
                    say ("   LED SEL A=%d B=%d  MON A=%d B=%d  PA=%04x DDR=%04x\n", m.audioTrackLed (0), m.audioTrackLed (1),
                                 m.audioTrackLed (2), m.audioTrackLed (3), m.imp.padat, m.imp.paddr);
                else if (op == "dn") { m.kpc.button ((int) std::strtol (arg.c_str(), nullptr, 16), true); d.runMs (100); d.note ("abajo " + arg); }
                else if (op == "up") { m.kpc.button ((int) std::strtol (arg.c_str(), nullptr, 16), false); d.runMs (100); d.note ("arriba " + arg); }
                else if (op == "x")   // x=AA,BB: mantener AA, pulsar BB, soltar AA (RECORD+PLAY)
                {
                    const int a = (int) std::strtol (arg.c_str(), nullptr, 16), b = (int) std::strtol (arg.c_str() + arg.find (',') + 1, nullptr, 16);
                    m.kpc.button (a, true); d.runMs (200); m.kpc.button (b, true); d.runMs (150); m.kpc.button (b, false); d.runMs (150); m.kpc.button (a, false); d.runMs (300);
                    d.note ("combinado " + arg);
                }
                else if (op == "E") { g_esLog = arg == "1"; }
                else if (op == "W")   // W=ARCHIVO: vuelca la DRAM
                { std::ofstream f (arg, std::ios::binary); f.write ((const char*) m.dram.data(), (std::streamsize) m.dram.size()); }
                else if (op == "B")
                    for (int i = 0; i < 2; ++i) { say ("   SCC%d mrblr %u:", i + 1, m.imp.mrblr (i)); for (int k = 0; k < 8; ++k) { uint16_t st; const auto p = m.imp.rxBd (i, k, &st); say (" %04x@%06x", st, p); } say ("\n"); }
                else if (op == "I") { say ("   IMR %04x ISR:", m.imp.imrValue()); for (int b = 0; b < 16; ++b) say (" %d=%u", b, m.imp.ackCount[b]); say ("\n"); }
                else if (op == "K")   // K=1: bytes de la placa al panel (K=0 los deja de mostrar)
                {
                    if (arg == "1") m.kpc.onBoardByte = [] (uint8_t b) { if (b >= 0x20 && b < 0x60) std::printf ("%c", (char) b); else std::printf ("<%02x>", b); };
                    else { m.kpc.onBoardByte = nullptr; std::printf ("\n"); }
                }
                else if (op == "C") d.captureRight = arg == "r";
                else if (op == "S")   // pantalla; los caracteres subrayados (campo con el cursor) entre [ ]
                {
                    const auto sc = m.kpc.screen();
                    std::string line;
                    for (int c = 0; c < (int) sc.text[0].size(); ++c)
                    {
                        const bool ul = (sc.attr[0][(size_t) c] & 2) != 0, prev = c > 0 && (sc.attr[0][(size_t) c - 1] & 2) != 0;
                        if (ul && ! prev) line += '[';
                        if (! ul && prev) line += ']';
                        line += sc.text[0][(size_t) c] ? sc.text[0][(size_t) c] : ' ';
                    }
                    say ("   PANTALLA %s\n", line.c_str());
                }
                else if (op == "V")   // voces del OTTO que suenan
                {
                    say ("   entrada leida %llu\n", (unsigned long long) m.inputReads);
                    m.otto.forEachVoice ([this] (int v, unsigned c, unsigned long long st, unsigned long long en, unsigned long long ac, unsigned lv, unsigned rv, unsigned long long fc, unsigned k1, unsigned k2) {
                        if ((c & 3) == 0 || v == 1) say ("   voz %2d ctl %04x start %llx end %llx acc %llx vol %x/%x freq %llx\n", v, c, st >> 11, en >> 11, ac >> 11, lv, rv, fc); });
                }
                else if (op == "i")   // i=HZ: senal senoidal en la entrada (0 = silencio)
                {
                    // i=HZ[,AMP[,SEGUNDOS]]
                    const double hz = std::atof (arg.c_str());
                    double amp = 0.5, secs = 120;
                    if (const auto c1 = arg.find (','); c1 != std::string::npos)
                    {
                        amp = std::atof (arg.c_str() + c1 + 1);
                        if (const auto c2 = arg.find (',', c1 + 1); c2 != std::string::npos) secs = std::atof (arg.c_str() + c2 + 1);
                    }
                    if (hz <= 0) d.feed = nullptr;
                    else
                    {
                        sine.rate = 44100.0; sine.mono.assign ((size_t) (44100 * secs), 0.0f);
                        for (size_t i = 0; i < sine.mono.size(); ++i) sine.mono[i] = (float) (amp * std::sin (2 * kPi * hz * (double) i / 44100.0));
                        d.feed = &sine; d.feedPos = 0; d.feedDone = false;
                    }
                }
                else if (op == "o")   // o=MS[,FMIN,FMAX]: nivel y altura de la salida durante MS
                {
                    std::vector<float> cap; d.capture = &cap; d.runMs (std::atof (arg.c_str())); d.capture = nullptr;
                    double e = 0; float pk = 0; for (float v : cap) { e += (double) v * v; pk = std::max (pk, std::fabs (v)); }
                    const double rms = cap.empty() ? 0 : std::sqrt (e / (double) cap.size());
                    const double f = cap.size() > 4000 ? PanelDriver::pitch (cap, cap.size() / 4, cap.size() / 3, m.audioRate(), 40, 3000) : 0;
                    double tone = 0;
                    if (const auto cm = arg.find (','); cm != std::string::npos && ! cap.empty())
                    {
                        // amplitud del tono: el maximo en +-2 % (la frecuencia exacta depende del reloj del OTTO)
                        const double hz0 = std::atof (arg.c_str() + cm + 1);
                        for (int st = -20; st <= 20; ++st)
                        {
                            const double w = 2 * kPi * hz0 * (1.0 + st * 0.001) / m.audioRate();
                            double I = 0, Q = 0; for (size_t k = 0; k < cap.size(); ++k) { I += cap[k] * std::cos (w * (double) k); Q += cap[k] * std::sin (w * (double) k); }
                            tone = std::max (tone, 2 * std::sqrt (I * I + Q * Q) / (double) cap.size());
                        }
                    }
                    lastTone = tone;
                    say ("   salida %s ms: rms %.4f pico %.3f altura %.1f Hz tono %.4f\n", arg.c_str(), rms, pk, f, tone);
                    lastRms = rms; lastHz = f;
                }
                else if (op == "G") check (lastTone >= std::atof (arg.c_str()), "tono >= " + arg + " (" + std::to_string (lastTone) + ")");
                else if (op == "g") check (lastTone <= std::atof (arg.c_str()), "tono <= " + arg + " (" + std::to_string (lastTone) + ")");
                else if (op == "R") check (lastRms >= std::atof (arg.c_str()), "salida rms >= " + arg + " (" + std::to_string (lastRms) + ")");
                else if (op == "Q") check (lastRms <= std::atof (arg.c_str()), "salida rms <= " + arg + " (" + std::to_string (lastRms) + ")");
                else if (op == "F") { const double want = std::atof (arg.c_str()); check (std::fabs (lastHz - want) < want * 0.03, "altura ~" + arg + " Hz (" + std::to_string (lastHz) + ")"); }
                else if (op == "n") { typeNameOnScreen (d, arg); d.note ("nombre " + arg); }
                else if (op == "M") { mark = midi.size(); }
                else if (op == "D")   // D=MS: accesos a dispositivos (por direccion y sentido)
                {
                    std::map<std::pair<unsigned, bool>, int> h; std::map<unsigned, unsigned> lastW;
                    m.onDeviceAccess = [&h, &lastW] (uint32_t a, bool w, uint8_t v) { h[{ a, w }]++; if (w) lastW[a] = v; };
                    d.runMs (std::atof (arg.c_str()));
                    m.onDeviceAccess = nullptr;
                    for (auto& kv : h) say ("   %06x %s x%d%s\n", kv.first.first, kv.first.second ? "W" : "R", kv.second, kv.first.second ? (" ultimo " + std::to_string (lastW[kv.first.first])).c_str() : "");
                }
                else if (op == "P")   // P=MS: histograma de PC (donde esta el programa)
                {
                    std::map<unsigned, int> h;
                    const int n = std::atoi (arg.c_str());
                    for (int i = 0; i < n * 4; ++i) { m.run (4000); h[m68k_get_reg (nullptr, M68K_REG_PC) & 0xFFFFF0]++; float l[256], r[256]; while (m.readAudio (l, r, 256) > 0) {} }
                    std::vector<std::pair<int, unsigned>> v; for (auto& kv : h) v.push_back ({ kv.second, kv.first });
                    std::sort (v.rbegin(), v.rend());
                    for (size_t i = 0; i < v.size() && i < 12; ++i) say ("   PC %06x: %d\n", v[i].second, v[i].first);
                }
                else if (op == "N")   // N=minimo: notas recibidas por el MIDI OUT desde la marca
                {
                    const auto on = noteOns (mark);
                    std::string ls;
                    for (size_t i = 0; i < on.size() && i < 24; ++i) { char b[48]; std::snprintf (b, sizeof b, " %d/%d@%.0fms", on[i].first / 128 + 1, on[i].first % 128, (double) (on[i].second - (on.empty() ? 0 : on[0].second)) / 16000.0); ls += b; }
                    check ((int) on.size() >= std::atoi (arg.c_str()), "MIDI OUT: " + std::to_string (on.size()) + " notas (canal/nota@ms):" + ls);
                }
                else if (op == "RB")   // reiniciar la maquina y arrancar otra vez el sistema (como POWER)
                {
                    std::string err; m.reset(); const bool ok = ! osImage.empty() && d.boot (osImage, err);
                    check (ok, "reinicio y arranque del sistema");
                }
                else if (op == "q" || op == "mq")   // q=NOTA,MS (teclado) / mq=NOTA,MS (por el MIDI IN): mide la envolvente
                {
                    const int note = std::atoi (arg.c_str()); const auto cm = arg.find (',');
                    const double hold = cm == std::string::npos ? 1000 : std::atof (arg.c_str() + cm + 1);
                    std::vector<float> cap; d.capture = &cap;
                    if (op == "q") { m.kpc.key (note, 100); d.runMs (hold); m.kpc.key (note, 0); d.runMs (400); }
                    else
                    {
                        const uint8_t on[3] = { 0x90, (uint8_t) note, 100 }, off[3] = { 0x80, (uint8_t) note, 0 };
                        m.midiIn (on, 3); d.runMs (hold); m.midiIn (off, 3); d.runMs (400);
                    }
                    d.capture = nullptr;
                    float pk = 0; for (float v : cap) pk = std::max (pk, std::fabs (v));
                    // duracion: desde el primer hasta el ultimo bloque de 5 ms con pico > 25 % del maximo
                    const size_t blk = (size_t) (m.audioRate() * 0.005);
                    long first = -1, last = -1;
                    for (size_t b = 0; b + blk <= cap.size(); b += blk)
                    {
                        float bp = 0; for (size_t k = 0; k < blk; ++k) bp = std::max (bp, std::fabs (cap[b + k]));
                        if (bp > pk * 0.25f) { if (first < 0) first = (long) b; last = (long) (b + blk); }
                    }
                    lastPk = pk; lastDur = first < 0 ? 0 : (double) (last - first) * 1000.0 / m.audioRate();
                    std::string segs;
                    if (first >= 0)
                    {
                        const size_t len = (size_t) (last - first), seg = std::max<size_t> (1, len / 10);
                        for (int g = 0; g < 10; ++g)
                        {
                            double e = 0; size_t n = 0;
                            for (size_t k = (size_t) first + (size_t) g * seg; k < (size_t) first + (size_t) (g + 1) * seg && k < cap.size(); ++k) { e += (double) cap[k] * cap[k]; ++n; }
                            const double r = n ? std::sqrt (e / (double) n) : 0;
                            if (g == 1) segFirst = r / 2; if (g == 2) segFirst += r / 2;   // tramos 2-3 (el 1 lleva el ataque)
                            if (g == 6) segLast = r / 2; if (g == 7) segLast += r / 2;     // tramos 7-8 (el 9 y el 10, la caida)
                            char b[16]; std::snprintf (b, sizeof b, " %.3f", r); segs += b;
                        }
                        lastHz = PanelDriver::pitch (cap, (size_t) first + (size_t) (len / 4), std::min<size_t> (len / 3, (size_t) m.audioRate() / 4), m.audioRate(), 40, 3000);
                    }
                    say ("   nota %d %.0f ms: pico %.3f duracion %.0f ms altura %.1f Hz tramos%s\n", note, hold, pk, lastDur, lastHz, segs.c_str());
                }
                else if (op == "pk") check (lastPk >= std::atof (arg.c_str()), "pico >= " + arg + " (" + std::to_string (lastPk) + ")");
                else if (op == "pq") check (lastPk <= std::atof (arg.c_str()), "pico <= " + arg + " (" + std::to_string (lastPk) + ")");
                else if (op == "du") check (lastDur >= std::atof (arg.c_str()), "duracion >= " + arg + " ms (" + std::to_string (lastDur) + ")");
                else if (op == "dl") check (lastDur <= std::atof (arg.c_str()), "duracion <= " + arg + " ms (" + std::to_string (lastDur) + ")");
                else if (op == "cr") check (segLast >= segFirst * std::atof (arg.c_str()), "crece: final/inicio >= " + arg + " (" + std::to_string (segLast / std::max (1e-9, segFirst)) + ")");
                else if (op == "de") check (segLast <= segFirst * std::atof (arg.c_str()), "decae: final/inicio <= " + arg + " (" + std::to_string (segLast / std::max (1e-9, segFirst)) + ")");
                else if (op == "ad")   // ad=CANAL,VALOR: entrada analogica (10 bits; 5 = DATA ENTRY, 3 = VOLUME)
                {
                    const int ch = std::atoi (arg.c_str()); const int v = std::atoi (arg.c_str() + arg.find (',') + 1);
                    m.analog[(size_t) (ch & 7)] = (uint16_t) (std::clamp (v, 0, 1023) << 6); d.runMs (300);
                    d.note ("analogica " + arg);
                }
                else if (op == "fl" || op == "fr")   // fl=TEXTO / fr=TEXTO: flecha izquierda / derecha hasta ver TEXTO
                {
                    bool ok = d.screen().find (arg) != std::string::npos;
                    for (int k = 0; k < 16 && ! ok; ++k) { d.press (op == "fl" ? 0x10 : 0x11); ok = d.screen().find (arg) != std::string::npos; }
                    d.note ("campo " + arg + (ok ? "" : " NO ENCONTRADO"));
                    check (ok, "campo " + arg + " [" + d.screen() + "]");
                }
                else if (op == "lv")   // lv=ABCD: luces SELECTED A, SELECTED B, SOURCE MONITOR A, SOURCE MONITOR B (1/0)
                {
                    std::string got; for (int k = 0; k < 4; ++k) got += m.audioTrackLed (k) ? '1' : '0';
                    check (got == arg, "luces de Audio Tracks " + got + " (esperado " + arg + ")");
                }
                else if (op == "Nx") { const auto on = noteOns (mark); check ((int) on.size() <= std::atoi (arg.c_str()), "MIDI OUT: " + std::to_string (on.size()) + " notas (como mucho " + arg + ")"); }
                else if (op == "pt")   // pt=I,1|0: Patch Select izquierdo (0) o derecho (1) pulsado o suelto
                {
                    const int i = std::atoi (arg.c_str()); const bool dn = arg.find (",1") != std::string::npos;
                    m.patchSelect (i, dn); d.runMs (300); d.note ("patch select " + arg);
                }
                else if (op == "Z")   // Z=N1,N2,...: las primeras notas desde la marca son esas, en orden
                {
                    const auto on = noteOns (mark);
                    std::vector<int> want; for (size_t q = 0; q < arg.size();) { want.push_back (std::atoi (arg.c_str() + q)); const auto cm = arg.find (',', q); if (cm == std::string::npos) break; q = cm + 1; }
                    bool ok = on.size() >= want.size();
                    std::string got;
                    for (size_t q = 0; q < want.size() && q < on.size(); ++q) { got += std::to_string (on[q].first % 128) + " "; if (on[q].first % 128 != want[q]) ok = false; }
                    check (ok, "notas en orden " + arg + " (salieron " + got + ")");
                }
                else if (op == "T")   // T=BPM: el reloj MIDI desde la marca va a ese tempo
                {
                    std::vector<uint64_t> f8; for (size_t i = mark; i < midi.size(); ++i) if (midi[i].first == 0xF8) f8.push_back (midi[i].second);
                    const double ms = f8.size() > 10 ? (double) (f8.back() - f8.front()) / (double) (f8.size() - 1) / 16000.0 : 0;
                    const double want = 60000.0 / std::atof (arg.c_str()) / 24.0;
                    check (std::abs (ms - want) < 0.02, "reloj MIDI " + std::to_string (ms) + " ms (esperado " + std::to_string (want) + ")");
                }
            }
        }
        template <typename... A> void say (const char* fmt, A... a) { if (verbose) std::printf (fmt, a...); }
        void say (const char* s) { if (verbose) std::fputs (s, stdout); }
    };
}
