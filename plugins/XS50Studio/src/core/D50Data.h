// XS-50: datos del sintetizador lineal de 1987 (Roland D-50) leidos de las ROM del propio usuario.
//
// ROM de PCM (2 x 256 KB, IC30 = A y IC29 = B; los volcados de 512 KB traen la misma mitad repetida):
//   cada palabra de 16 bits son 2 bytes seguidos [par, impar] de la misma ROM; A son las palabras 0-131071
//   y B las 131072-262143. Formato logaritmico (como el chip LA32):
//     signo  = bit 7 del byte par
//     magnitud (14 bits) = bit 6 del impar (el mas alto), bits 6-0 del par, bits 5-0 del impar
//     lineal = signo * 2^((magnitud - 16383) / 1024)      (1024 pasos por octava)
// ROM del sistema (64 KB): en la posicion de los nombres de los 100 sonidos ("MarmbaVibes...", 6 letras cada
//   uno) estan tambien las tablas de los sonidos: +0x300 el codigo de tamano (bit 3 = bucle, tamano =
//   0x800 << (codigo & 7) palabras) y +0x380 el inicio (0x40 + inicio / 0x800). Los sonidos estan afinados
//   en multiplos de 62,5 Hz a 32 kHz.
// Todo esto se dedujo mirando los datos (no se copio codigo de ningun otro proyecto).
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace xs50
{
struct PcmWave
{
    std::string name;   // nombre corto del sistema (6 letras)
    uint32_t start = 0, length = 0;
    bool loop = false;
};

class PcmRom
{
public:
    // a y b: ROM IC30 e IC29 (256 o 512 KB cada una). Tambien vale una sola de 512 KB distinta (a + b juntas).
    bool loadPcm (const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, std::string& error);
    // sistema de 64 KB (cualquier version 1.xx o 2.xx)
    bool loadProgram (const std::vector<uint8_t>& program, std::string& error);
    bool ready() const { return ! samples.empty() && waves.size() == 100; }

    const std::vector<float>& data() const { return samples; }
    const PcmWave& wave (int i) const { return waves[(size_t) i]; }
    std::string version;   // "D-50 Ver 1.06"...

    // un sonido tocado a la velocidad nativa (32 kHz) da su nota en 250 Hz: incremento = frecuencia / kRootHz
    static constexpr double kRootHz = 250.0;
    static constexpr double kNativeRate = 32000.0;

private:
    std::vector<float> samples;
    std::vector<PcmWave> waves;
};

//==============================================================================
// Patch del D-50: 7 bloques de 64 bytes (448 bytes, como en el sysex)
enum Block { UP1 = 0, UP2, UCOM, LP1, LP2, LCOM, PATCH };

// desplazamientos dentro de un parcial
namespace pp
{
    enum : int
    {
        coarse = 0x00, fine, pitchKF, lfoMode, penvMode, bendMode, waveform, pcmWave, pw, pwVelo, pwLfoSel, pwLfoDepth, pwAfter,
        tvfFreq = 0x0d, tvfReso, tvfKF, tvfBiasPoint, tvfBiasLevel, tvfEnvDepth, tvfEnvVelo, tvfEnvDepthKF, tvfEnvTimeKF,
        tvfT1 = 0x16, tvfT2, tvfT3, tvfT4, tvfT5, tvfL1, tvfL2, tvfL3, tvfSus, tvfEnd,
        tvfLfoSel = 0x20, tvfLfoDepth, tvfAfter,
        tvaLevel = 0x23, tvaVelo, tvaBiasPoint, tvaBiasLevel,
        tvaT1 = 0x27, tvaT2, tvaT3, tvaT4, tvaT5, tvaL1, tvaL2, tvaL3, tvaSus, tvaEnd,
        tvaVeloFollow = 0x31, tvaTimeKF, tvaLfoSel, tvaLfoDepth, tvaAfter
    };
}
// desplazamientos del comun de un tono
namespace tc
{
    enum : int
    {
        name = 0x00, structure = 0x0a, penvVelo, penvTimeKF, penvT1, penvT2, penvT3, penvT4,
        penvL0 = 0x11, penvL1, penvL2, penvSus, penvEnd,
        pitchLfoDepth = 0x16, leverMod, afterMod,
        lfo1Wave = 0x19, lfo1Rate, lfo1Delay, lfo1Sync, lfo2Wave, lfo2Rate, lfo2Delay, lfo2Sync, lfo3Wave, lfo3Rate, lfo3Delay, lfo3Sync,
        eqLowFreq = 0x25, eqLowGain, eqHighFreq, eqHighQ, eqHighGain,
        chorusType = 0x2a, chorusRate, chorusDepth, chorusBalance,
        partialMute = 0x2e, partialBalance
    };
}
// desplazamientos del patch
namespace pc
{
    enum : int
    {
        name = 0x00, keyMode = 0x12, splitPoint, portaMode, holdMode, uKeyShift, lKeyShift, uFine, lFine,
        benderRange = 0x1a, afterBend, portaTime, outputMode, reverbType, reverbBalance, totalVolume, toneBalance,
        chaseMode = 0x22, chaseLevel, chaseTime, midiTxCh, midiSepRxCh, midiTxProg
    };
}

struct Patch
{
    std::array<uint8_t, 448> d {};
    uint8_t& at (int block, int offset) { return d[(size_t) (block * 64 + offset)]; }
    uint8_t get (int block, int offset) const { return d[(size_t) (block * 64 + offset)]; }
    std::string name() const;                 // 18 letras
    void setName (const std::string& s);
    std::string toneName (bool upper) const;  // 10 letras
    void setToneName (bool upper, const std::string& s);
    static char decode (uint8_t c);
    static uint8_t encode (char c);
};

// Bancos en sysex del D-50 (DT1, modelo 14H). Devuelve los patches encontrados (memoria 1-64 o el patch en edicion).
std::vector<Patch> parseSysex (const std::vector<uint8_t>& syx, std::string& info);
std::vector<uint8_t> buildBankSysex (const std::vector<Patch>& bank, int deviceId = 0);
std::vector<uint8_t> buildPatchSysex (const Patch& p, int deviceId = 0);  // al area de edicion (00 00 00)

// Valores de muestra para la pantalla
std::string paramText (int block, int offset, int value);
int paramMax (int block, int offset);
} // namespace xs50
