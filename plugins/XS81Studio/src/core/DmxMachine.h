// XS-81 - la maquina: caja de ritmos digital de 1981 (Oberheim DMX) con el sistema y las ROM de sonido del
// propio usuario. Z80 a 2,4576 MHz, 8 KB de EPROM en 0x0000, 8 KB de RAM con pila en 0x2000, todo lo demas en
// puertos de E/S; 8 tarjetas de voz (DAC companded AM6070, reloj de muestreo con 555, envolvente RC, filtro de
// reconstruccion de 3 Sallen-Key) y mezcla estereo con resistencias fijas.
//
// Los datos del hardware (mapa, puertos, valores de componentes y ecuaciones de los circuitos) vienen del
// driver obdmx de MAME (src/mame/oberheim/dmx.cpp, m1macrophage, licencia BSD-3-Clause), del AM6070/DAC76
// (dac76.cpp, Dirk Best, BSD-3-Clause) y de la tabla de segmentos del DL1414 (dl1416.cpp, Dirk Best y Vas Crabb,
// BSD-3-Clause), reescritos aqui como un emulador independiente. Ver LICENSE-MAME-BSD.txt.
#pragma once

#include "cpu/Z80Cpu.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace xs81
{
struct VoiceConfig
{
    float c2;           // condensador del 555 (afinacion)
    float c3;           // condensador de la envolvente (0 = sin envolvente)
    float r12, r17;     // variaciones de volumen / afinacion segun el modo de disparo
    bool splitRom;      // la ROM tiene dos sonidos (mitades)
    bool multiRom;      // 8 ROM (platillos)
    bool pitchControl;  // los disparos cambian la afinacion (toms) en vez del volumen
    enum class Decay { disabled, enabled, enabledOnTr12 } decay;
    enum class Early { enabled, enabledOnTr1 } early;
    float f[12];        // filtro: r15 r14 c5 c4 | r13 r18 c6 c7 | r19 r20 c8 c9
};

class VoiceCard
{
public:
    void configure (const VoiceConfig& c);
    void setRom (std::vector<uint8_t> r) { rom = std::move (r); }
    bool hasRom() const { return ! rom.empty(); }
    void trigger (bool tr0, bool tr1);
    void setPitchAdj (int t1Percent);          // 0-100 (trimpot T1)
    void reset();
    float process (double dt);                 // una muestra interna: tension a la salida del filtro
    bool active() const { return counting || (hasEg && egV > 1.0e-6f && counter > 0); }

private:
    void computePitch();
    void selectPitch();
    void clockTick();
    bool decayEnabled() const;
    bool earlyDecayEnabled() const;

    VoiceConfig cfg {};
    std::vector<uint8_t> rom;
    std::vector<float> cv, sampleT, iref, decayR;
    int t1 = 50;
    bool counting = false, decaying = false, hasEg = false;
    uint32_t counter = 0;
    int mode = 0;
    double period = 1.0 / 27000.0, phase = 0.0;
    float dacY = 0.0f;                         // salida del DAC sin la corriente de referencia
    float fixedIref = 0.0f, egV = 0.0f, egTarget = 0.0f, egRc = 1.0f;
    struct Biquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0; double run (double x); } filt[3];
    double filtRate = 0.0;
    void setupFilters (double rate);
};

class DmxMachine : public sp1200::Bus
{
public:
    static constexpr double kCpuHz = 4915200.0 / 2.0;   // cristal de 4,9152 MHz entre 2
    static constexpr double kRate = 96000.0;             // frecuencia interna del audio

    enum Voice { bass = 0, snare, hihat, smallToms, largeToms, perc1, perc2, cymbal, numVoices };
    static const char* voiceName (int v);

    DmxMachine();
    bool loadSystem (const std::vector<uint8_t>& u18, const std::vector<uint8_t>& u17);
    void loadVoiceRom (int voice, std::vector<uint8_t> data) { voices[(size_t) voice].setRom (std::move (data)); }
    bool voiceHasRom (int v) const { return voices[(size_t) v].hasRom(); }
    void reset();

    // una muestra interna (kRate): out[0..1] = mezcla estereo, out[2..9] = las 8 salidas individuales
    void step (float out[10]);

    // ---- panel ----
    std::array<uint8_t, 6> buttons {};          // puertos 0-5: bit puesto = tecla pulsada
    std::array<int, 10> faders { { 100, 100, 100, 100, 100, 100, 100, 100, 100, 100 } };   // P1-P10 en %
    std::array<int, 8> pitchAdj { { 50, 50, 50, 50, 50, 50, 50, 50 } };                 // trimpots en %
    bool memoryProtect = false;
    void setFader (int p, int percent);
    void setPitch (int voice, int percent);

    // pantalla: 16 caracteres (4 DL1414), de izquierda a derecha
    std::array<char, 16> display {};
    uint32_t displaySerial = 0;
    static uint16_t segments (char c);          // segmentos del DL1414 (orden de MAME)
    std::string displayText() const { return std::string (display.begin(), display.end()); }

    // memoria con pila (secuencias)
    std::vector<uint8_t> ram;
    sp1200::Z80Cpu cpu { *this };
    uint64_t triggerCount = 0;
    uint8_t newTriggers = 0;                     // bit v = la voz v se disparo (lo limpia quien lo lee)
    std::array<uint8_t, 8> lastVariant {};       // TR0 | TR1 << 1 del ultimo disparo de cada voz

    // Bus
    uint8_t memRead (uint16_t a) override;
    void memWrite (uint16_t a, uint8_t v) override;
    uint8_t ioRead (uint16_t port) override;
    void ioWrite (uint16_t port, uint8_t v) override;
    uint8_t interruptVector() override { irq = false; return 0xff; }
    bool irqLine() override { return irq; }
    void tick() override;

private:
    void genTrigger (int group, uint8_t data);
    void refreshIntFlipflop();
    void updateMix (int v);
    void updateMaster();

    std::vector<uint8_t> rom;   // 8 KB
    std::array<VoiceCard, numVoices> voices;
    bool irq = false;
    // temporizador 40103 (U11) a CPU/256
    uint8_t timerPreset = 0xff;
    bool timerEnabled = true;
    int timerValue = 0xff;
    int timerOut = 1, ffClock = 0, timerDiv = 0;
    // metronomo
    bool metOn = false, metMix = false, metHigh = false;
    double metLeft = 0.0;
    // mezcla
    std::array<float, numVoices + 1> gainL {}, gainR {}, hpA {}, hpX {}, hpY {};
    float master = 0.04f;
    double cycleAcc = 0.0;
};
    // Teclas del usuario -> maquina. Con ERASE sostenida, el sistema borra un golpe cuando la tecla del
    // instrumento se pulsa justo despues de que ese golpe suena (unos 0-100 ms). Para que "mantener ERASE +
    // instrumento" borre todos sus golpes al pasar, la tecla sostenida se vuelve a pulsar sola 10 ms despues
    // de cada disparo de su voz.
    struct KeyFeeder
    {
        static constexpr int kColVoice[8] = { 0, 1, 2, 3, 4, 7, 5, 6 };   // columna del panel -> voz
        std::array<uint8_t, 6> prev {};
        std::array<double, 24> downAt {}, pulseAt {};
        void reset() { prev.fill (0); downAt.fill (-10.0); pulseAt.fill (-10.0); }
        KeyFeeder() { reset(); }
        void beforeStep (DmxMachine& m, const std::array<uint8_t, 6>& held, double now)
        {
            for (int p = 3; p <= 5; ++p)
            {
                const uint8_t rising = uint8_t (held[(size_t) p] & ~prev[(size_t) p]);
                for (int b = 0; b < 8; ++b) if ((rising >> b) & 1) downAt[(size_t) ((p - 3) * 8 + b)] = now;
            }
            prev = held;
            const bool erase = (held[2] & 2) != 0;
            for (int p = 0; p < 6; ++p)
            {
                uint8_t out = held[(size_t) p];
                if (erase && p >= 3)
                {
                    out = 0;
                    for (int b = 0; b < 8; ++b)
                    {
                        if (! ((held[(size_t) p] >> b) & 1)) continue;
                        const auto k = (size_t) ((p - 3) * 8 + b);
                        if (now - downAt[k] < 0.06 || (now >= pulseAt[k] && now < pulseAt[k] + 0.05)) out |= uint8_t (1 << b);
                    }
                }
                m.buttons[(size_t) p] = out;
            }
        }
        void afterStep (uint8_t t, const std::array<uint8_t, 6>& held, double now)
        {
            if (t == 0 || ! (held[2] & 2)) return;
            for (int p = 3; p <= 5; ++p)
                for (int b = 0; b < 8; ++b)
                    if (((held[(size_t) p] >> b) & 1) && ((t >> kColVoice[b]) & 1))
                    {
                        const auto k = (size_t) ((p - 3) * 8 + b);
                        if (now - pulseAt[k] > 0.12) pulseAt[k] = now + 0.01;
                    }
        }
    };
} // namespace xs81
