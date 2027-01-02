// XS-12 Turbo - la maquina: Z-80A, EPROM A (16 KB en 0x0000) y B (8 KB en 0x4000), RAM desde 0x6000,
// CTC en 0x48-0x4B, SIO en 0x50-0x53, LCD HD44780 en 0xA0-0xA3, teclado en 0x58, ADC de faders en 0xC0,
// registros de voz 0x80-0x87 / 0x94 / 0x98 / 0x9C y datos de la memoria de sonido en 0x40-0x41.
// (Mapa sacado del propio sistema 2.6: tablas de vectores, rutinas del LCD, del teclado y de los faders.)
#pragma once

#include "cpu/Z80Cpu.h"
#include "hardware/Hd44780.h"
#include "hardware/Z80Ctc.h"
#include "hardware/Z80Sio.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace sp12
{
class Sp12Machine final : public sp1200::Bus
{
public:
    Sp12Machine();
    bool loadRoms (const std::vector<uint8_t>& a, const std::vector<uint8_t>& b);
    void reset();
    void run (uint64_t cycles) { cpu.run (cycles); }
    double clockHz() const { return 3.3e6; }

    // entradas
    std::array<uint8_t, 8> keyRows {};          // bit puesto = tecla pulsada (fila 0-7, bits 3-7)
    std::array<uint8_t, 8> sliders {};          // 0-255 (canales del ADC)

    // salidas / estado
    Hd44780 lcd;
    Z80Ctc ctc;
    Z80Sio sio;
    uint8_t led88 = 0, led8c = 0, led90 = 0;
    std::map<uint8_t, int> ioReads, ioWrites;
    std::vector<std::pair<uint8_t, uint8_t>> writeLog;   // (puerto, valor) para el analisis
    bool logWrites = false;
    sp1200::Z80Cpu cpu { *this };

    // registros de voz
    uint8_t voiceSelect = 0;
    std::array<uint16_t, 64> voiceRegs {};       // [voz*8 + funcion]
    std::array<uint8_t, 8> levels {};

    // Memoria de sonido: 8 bancos de 64 K muestras de 12 bits. El banco lo dan los 3 bits bajos del
    // puerto de cada voz (0x80-0x87); el CPU usa el mismo valor (el sistema escribe igual los 8 puertos).
    // Bancos 0 y 1: ROM de fabrica (MS1+MS2 con LS12, MS3+MS4 con LS34). Los demas: RAM de usuario.
    std::vector<uint16_t> soundMem;
    std::array<bool, 8> bankIsRom {};
    // ms: 4 ROM de 32 KB (8 bits altos); ls: 2 ROM de 32 KB (4 bits bajos de dos muestras por byte)
    bool loadSoundRoms (const std::vector<uint8_t> ms[4], const std::vector<uint8_t> ls[2]);
    uint32_t cpuAddress() const { return (uint32_t (levels[0] & 7) << 16) | voiceRegs[7]; }

    // ---- motor de sonido (emulacion de alto nivel del controlador de voces) ----
    // Cada voz: registros 0 = contador (-longitud), 2 = contador del bucle, 3 = direccion, 4 = velocidad
    // (byte alto, 0x7F = afinacion normal). Al escribir el byte alto del registro 0 la voz arranca en la
    // direccion del registro 3; cada muestra suma 1 al contador y, al desbordar, salta al bucle
    // (registro 3 y 2 de ese momento) o se para si el contador del bucle es 0xFFFD.
    static constexpr double kSampleRate = 27500.0;    // 3,3 MHz / 120
    static constexpr int kCyclesPerSample = 120;
    struct Voice
    {
        bool active = false;
        uint16_t addr = 0, count = 0;
        double phase = 0;
        float out = 0;
        bool resolve = false;      // en la primera muestra se mira si el sonido tiene un reemplazo
        uint16_t startAddr = 0;
        std::shared_ptr<const std::vector<float>> repl;
        double replPos = 0;
    };
    // Sonidos importados (WAV/MP3 a 27,5 kHz): sustituyen al sonido que empieza en (banco << 16 | direccion).
    std::map<uint32_t, std::shared_ptr<const std::vector<float>>> replacements;
    // El proximo sonido que se dispare (al tocar el pad donde se solto el archivo) queda reemplazado por este.
    std::shared_ptr<const std::vector<float>> pendingCapture;
    uint32_t lastCapturedKey = 0xffffffff;
    std::array<Voice, 8> voices;
    // Genera una muestra a 27,5 kHz (ejecuta 120 ciclos del Z80) y deja las 8 salidas en ch[].
    void step (float ch[8]);      // la escalera del convertidor; los filtros de la placa van despues, a mas frecuencia (common/SpOutput.h)
    bool triggerLow (int channel) const { return channel == 0 ? ! (led88 & 0x20) : channel == 1 && ! (led88 & 0x10); }
    float metronome = 0.0f;        // salida del clic del metronomo (va a la mezcla con METRONOME VOLUME)
    int clickCount = 0;
    uint64_t voiceStarts = 0;     // disparos de voz (para las pruebas)
    uint8_t newStarts = 0;        // bit v = la voz v se disparo (lo limpia quien lo lee: MIDI del Studio Bridge)
    // Memoria que guarda la pila de la maquina (RAM del CPU y bancos de RAM de sonido 6 y 7).
    std::vector<uint8_t> saveMemory() const;
    bool loadMemory (const std::vector<uint8_t>& d);

    // Bus
    uint8_t memRead (uint16_t a) override;
    void memWrite (uint16_t a, uint8_t v) override;
    uint8_t ioRead (uint16_t port) override;
    void ioWrite (uint16_t port, uint8_t v) override;
    uint8_t interruptVector() override;
    bool irqLine() override { return ctc.pending() || sio.pending(); }
    void onReti() override { if (! ctc.reti()) sio.reti(); }
    void tick() override { ctc.tick(); }

private:
    void startVoice (int v);
    uint8_t lastPort88 = 0x78;
    int clickPos = -1;
    uint64_t lastClickCycle = 0;
    std::array<uint8_t, 0x4000> romA {};
    std::array<uint8_t, 0x2000> romB {};
    std::array<uint8_t, 0xA000> ram {};
    uint8_t row = 0, adcChannel = 0;
};
}
