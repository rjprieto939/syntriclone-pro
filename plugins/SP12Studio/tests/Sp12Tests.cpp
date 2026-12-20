// Pruebas del XS-12 Turbo con las EPROM del usuario (variable SP12_ROMS). Sin ROM, la prueba se salta.
#include "core/Sp12Machine.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
static std::vector<uint8_t> load (const std::string& p) { std::ifstream f (p, std::ios::binary); return std::vector<uint8_t> ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>()); }
static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s %s\n", ok ? "OK  " : "FALLO", what); if (! ok) ++failures; }

int main()
{
    const char* env = std::getenv ("SP12_ROMS");
    if (env == nullptr) { std::printf ("SP12_ROMS no definido: prueba saltada\n"); return 0; }
    const std::string d (env);
    sp12::Sp12Machine m;
    check (m.loadRoms (load (d + "/SP12A26.Bin"), load (d + "/SP12B26.Bin")), "EPROM del sistema cargadas");
    std::vector<uint8_t> ms[4] = { load (d + "/SP12MS1.bin"), load (d + "/SP12MS2.bin"), load (d + "/SP12MS3.bin"), load (d + "/SP12MS4.bin") };
    std::vector<uint8_t> ls[2] = { load (d + "/SP12LS12.bin"), load (d + "/SP12LS34.bin") };
    check (m.loadSoundRoms (ms, ls), "ROM de sonidos cargadas");
    m.sliders.fill (220);
    m.reset();
    float peak[8] {};
    bool meter = false;
    long activeSamples = 0;
    auto run = [&] (double s) { float ch[8]; for (int i = 0; i < (int) (s * 27500); ++i) { m.step (ch); if (meter) { for (int c = 0; c < 8; ++c) { peak[c] = std::max (peak[c], std::abs (ch[c])); if (m.voices[(size_t) c].active) ++activeSamples; } } } };
    auto press = [&] (int r, int b) { m.keyRows[(size_t) r] |= uint8_t (1 << b); run (0.08); m.keyRows[(size_t) r] &= uint8_t (~(1 << b)); run (0.15); };
    run (1.0);
    check (m.lcd.line (0).find ("SP-12 Turbo") != std::string::npos, "arranque: 'SP-12 Turbo' en la pantalla");
    run (1.6);
    // Set-up 23, 12 (Clear All Memory), YES
    press (4, 5); press (7, 5); press (7, 4); press (7, 6); press (7, 5); press (6, 3);
    run (8.0);
    check (m.lcd.line (0).find ("Song") != std::string::npos, "memoria inicializada: pantalla 'Song'");
    // grabar: RECORD/EDIT sostenido + RUN, tocar dos pads, RUN para parar y RUN otra vez para escuchar
    meter = false;
    press (4, 4); run (0.3);   // SONG/SEGMENT -> modo segmento
    const int clicksBefore = m.clickCount;
    m.keyRows[2] |= 1 << 3; run (0.1); press (1, 3); m.keyRows[2] &= uint8_t (~(1 << 3)); run (0.3);
    std::printf ("  [%s|%s] 8C=%02X 90=%02X\n", m.lcd.line (0).c_str(), m.lcd.line (1).c_str(), m.led8c, m.led90);
    press (1, 5); run (0.4); press (1, 6); run (1.5);
    const int clicks = m.clickCount - clicksBefore;
    press (1, 3); run (0.5);
    std::printf ("  clics del metronomo en 2,3 s: %d\n", clicks);
    check (clicks >= 3 && clicks <= 6, "metronomo a negras (120 BPM) mientras graba");
    std::printf ("  [%s|%s] 8C=%02X 90=%02X\n", m.lcd.line (0).c_str(), m.lcd.line (1).c_str(), m.led8c, m.led90);
    for (float& p : peak) p = 0;
    activeSamples = 0;
    meter = true; press (1, 3); run (4.0);
    const uint8_t playLeds = m.led90;
    press (1, 3);
    float sum = 0; for (float p : peak) sum += p;
    std::printf ("  reproduccion: 90=%02X suma de picos %.3f\n", playLeds, sum);
    check (sum > 0.05f, "el secuenciador reproduce lo grabado");
    // ERASE: grabando, ERASE (DELETE/ERASE) + pad 1 sostenidos borran los golpes de ese pad
    auto countPlay = [&] { const auto v0 = m.voiceStarts; press (1, 3); run (4.2); const auto n = m.voiceStarts - v0; press (1, 3); run (0.3); return n; };
    const auto before = countPlay();
    // como en la maquina: se borra grabando (RECORD/EDIT + RUN/STOP), con ERASE y el pad sostenidos
    const char* how = "grabando";
    m.keyRows[2] |= 1 << 3; run (0.1); press (1, 3); m.keyRows[2] &= uint8_t (~(1 << 3));
    run (0.2);
    m.keyRows[2] |= 1 << 6; run (0.05); m.keyRows[1] |= 1 << 5;
    run (std::getenv ("XS12_EDUR") ? std::atof (std::getenv ("XS12_EDUR")) : 4.5);
    m.keyRows[1] &= uint8_t (~(1 << 5)); m.keyRows[2] &= uint8_t (~(1 << 6));
    std::printf ("  [%s|%s] (borrando %s)\n", m.lcd.line (0).c_str(), m.lcd.line (1).c_str(), how);
    press (1, 3); run (0.3);
    const auto after = countPlay();
    std::printf ("  disparos por vuelta: antes %llu, despues de ERASE %llu\n", (unsigned long long) before, (unsigned long long) after);
    check (after < before, "ERASE + pad borra los golpes grabados de ese pad");
    for (float& p : peak) p = 0;
    meter = true;
    press (1, 5); press (1, 6); press (1, 7); press (0, 7);
    run (0.5);
    sum = 0; for (float p : peak) sum += p;
    check (sum > 0.05f, "los pads suenan");
    // MIDI nota 36 -> bombo
    for (float& p : peak) p = 0;
    m.sio.receive (0, 0x90); m.sio.receive (0, 36); m.sio.receive (0, 100); run (0.3);
    sum = 0; for (float p : peak) sum += p;
    check (sum > 0.02f, "MIDI nota 36 dispara un sonido");
    // sonido importado: una senoidal de 440 Hz sustituye al sonido del pad 1
    {
        auto sine = std::make_shared<std::vector<float>> (27500);
        for (size_t i = 0; i < sine->size(); ++i) (*sine)[i] = 0.9f * std::sin (6.2831853f * 440.0f * float (i) / 27500.0f);
        m.pendingCapture = sine;
        press (1, 5); run (0.2);
        check (m.lastCapturedKey != 0xffffffff && m.replacements.count (m.lastCapturedKey) == 1, "WAV arrastrado: queda asignado al sonido del pad 1");
        for (float& p : peak) p = 0;
        press (1, 5); run (0.3);
        float best = 0; for (float p : peak) best = std::max (best, p);
        check (best > 0.3f, "el pad 1 toca el sonido importado");
        std::printf ("  pico del sonido importado %.3f\n", best);
    }
    std::printf ("%s\n", failures == 0 ? "TODO BIEN" : "HAY FALLOS");
    return failures == 0 ? 0 : 1;
}
