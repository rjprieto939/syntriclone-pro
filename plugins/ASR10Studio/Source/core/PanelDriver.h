#pragma once
// Manejo del panel como un usuario (botones, teclas, lectura de la pantalla) para automatizar flujos del
// sistema operativo real: disquetes con WAV, pruebas de funciones.
#include "core/Asr10Machine.h"
#include "core/DiskBuilder.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace asr10
{
    constexpr double cyclesPerMs = 16000.0;

    struct PanelDriver
    {
        Asr10Machine& m;
        std::function<void (const std::string&)> log;
        const DiskBuilder::Sound* feed = nullptr;   // sonido que entra por la entrada de sampleo
        std::vector<float>* capture = nullptr;       // si no es nulo, guarda la salida (izquierda)
        std::vector<float>* captureMix = nullptr;    // o los dos canales sumados
        bool captureRight = false;                   // guardar el canal derecho en vez del izquierdo
        double feedPos = 0.0, feedAcc = 0.0;
        bool feedDone = false;

        std::string screen() const
        {
            auto s = m.kpc.screenText();
            if (auto nl = s.find ('\n'); nl != std::string::npos) s.resize (nl);
            while (! s.empty() && s.back() == ' ') s.pop_back();
            return s;
        }
        void note (const std::string& what) { if (log) log (what + "  [" + screen() + "]"); }

        void runMs (double ms)
        {
            const int slices = std::max (1, (int) (ms / 1.0));
            for (int i = 0; i < slices; ++i)
            {
                m.run ((int) cyclesPerMs);
                pump (1.0);
                float l[256], r[256];
                int got;
                while ((got = m.readAudio (l, r, 256)) > 0) if (captureMix) for (int k = 0; k < got; ++k) captureMix->push_back ((l[k] + r[k]) * 0.5f); else if (capture) capture->insert (capture->end(), captureRight ? r : l, (captureRight ? r : l) + got);
            }
        }
        void pump (double ms)
        {
            if (feed == nullptr) return;
            const double adc = m.adcRate();
            feedAcc += adc * ms / 1000.0;
            const int n = (int) feedAcc;
            feedAcc -= n;
            if (n <= 0) return;
            std::vector<float> l ((size_t) n);
            const double step = feed->rate / adc;
            const auto len = (double) feed->mono.size();
            for (int i = 0; i < n; ++i)
            {
                float v = 0.0f;
                if (feedPos + 1.0 < len)
                {
                    const auto i0 = (size_t) feedPos;
                    const float t = (float) (feedPos - (double) i0);
                    v = feed->mono[i0] + (feed->mono[i0 + 1] - feed->mono[i0]) * t;
                    feedPos += step;
                }
                else feedDone = true;
                l[(size_t) i] = v;
            }
            m.pushInput (l.data(), l.data(), n);
        }
        void press (int code, const char* label = nullptr)
        {
            m.kpc.button (code, true); runMs (150); m.kpc.button (code, false); runMs (700);
            if (label != nullptr) note (label);
        }
        bool waitFor (const std::vector<std::string>& any, double timeoutMs, std::string* which = nullptr)
        {
            for (double t = 0; t < timeoutMs; t += 50)
            {
                const auto s = screen();
                for (auto& a : any) if (s.find (a) != std::string::npos) { if (which) *which = a; return true; }
                runMs (50);
            }
            return false;
        }
        void key (int note, double holdMs, int vel = 100) { m.kpc.key (note, vel); runMs (holdMs); m.kpc.key (note, 0); }
        /** Arranque: las EPROM piden el disco a los 2,6 s; espera a la pantalla principal. */
        bool boot (const std::vector<uint8_t>& os, std::string& err)
        {
            runMs (2600);
            const bool hfe = os.size() >= 8 && std::equal (os.begin(), os.begin() + 8, "HXCPICFE");
            if (! (hfe ? m.fdc.disk.loadHfe (os, err, "OS") : m.fdc.disk.loadBytes (os, err, "OS"))) return false;
            for (int s = 0; s < 150 && screen().find ("FILE") == std::string::npos; ++s) runMs (1000);
            return screen().find ("FILE") != std::string::npos;
        }
        /** Altura de la salida por autocorrelacion normalizada (primer maximo que llega al 90 %). */
        static double pitch (const std::vector<float>& b, size_t start, size_t n, double rate, double fmin, double fmax)
        {
            const int lo = (int) (rate / fmax), hi = (int) (rate / fmin) + 1;
            if (lo < 2 || start + n + (size_t) hi + 2 > b.size()) return 0.0;
            auto ac = [&] (int L) { double c = 0, e0 = 0, e1 = 0; for (size_t i = 0; i < n; ++i) { const double x = b[start + i], y = b[start + i + (size_t) L]; c += x * y; e0 += x * x; e1 += y * y; } return c / std::sqrt (e0 * e1 + 1e-30); };
            std::vector<double> r ((size_t) hi + 2, 0.0); double mx = -1;
            for (int L = lo - 1; L <= hi + 1; ++L) { r[(size_t) L] = ac (L); if (L >= lo && L <= hi) mx = std::max (mx, r[(size_t) L]); }
            for (int L = lo; L <= hi; ++L)
                if (r[(size_t) L] >= 0.9 * mx && r[(size_t) L] >= r[(size_t) L - 1] && r[(size_t) L] >= r[(size_t) L + 1])
                {
                    const double y0 = r[(size_t) L - 1], y1 = r[(size_t) L], y2 = r[(size_t) L + 1], den = y0 - 2 * y1 + y2;
                    return rate / (L + (std::abs (den) > 1e-12 ? 0.5 * (y0 - y2) / den : 0.0));
                }
            return 0.0;
        }
        /** Toca una nota y devuelve su altura (y el pico en peak). */
        double playPitch (int note, double fmin, double fmax, float* peak = nullptr)
        {
            std::vector<float> cap; capture = &cap;
            m.kpc.key (note, 100); runMs (700); m.kpc.key (note, 0); runMs (300);
            capture = nullptr;
            float pk = 0; for (float v : cap) pk = std::max (pk, std::fabs (v));
            if (peak) *peak = pk;
            const size_t start = (size_t) (m.audioRate() * 0.15);
            return pitch (cap, start, (size_t) (m.audioRate() * 0.25), m.audioRate(), fmin, fmax);
        }
        /** En una lista de comandos: baja con la flecha arriba hasta que la pantalla muestre `item`. */
        bool scrollTo (const std::string& item, int maxSteps = 16)
        {
            for (int i = 0; i <= maxSteps; ++i)
            {
                if (screen().find (item) != std::string::npos) return true;
                press (0x0a);
            }
            return false;
        }
    };
}
