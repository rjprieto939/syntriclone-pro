#include "core/DmxMachine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace xs81
{
namespace
{
    constexpr float VCC = 5.0f;
    constexpr float kPi = 3.14159265358979f;
    float k (float v) { return v * 1.0e3f; }
    float uF (float v) { return v * 1.0e-6f; }
    float pF (float v) { return v * 1.0e-12f; }
    float par2 (float a, float b) { return a * b / (a + b); }
    float par3 (float a, float b, float c) { return 1.0f / (1.0f / a + 1.0f / b + 1.0f / c); }
    float divider (float rTop, float rBottom) { return rBottom / (rTop + rBottom); }   // RES_VOLTAGE_DIVIDER
    double potLaw (double x)                                                            // RES_AUDIO_POT_LAW
    {
        constexpr double mid = 0.1, B = (1.0 / mid - 1.0) * (1.0 / mid - 1.0), A = 1.0 / (B - 1.0);
        return A * std::pow (B, x) - A;
    }

    // AM6070 / DAC76: signo, 3 bits de cuerda, 4 de paso (dac76.cpp)
    constexpr int kChord[8] = { 0, 33, 99, 231, 495, 1023, 2079, 4191 };
    float dacValue (uint8_t s)
    {
        const int chord = (s >> 4) & 7, step = s & 15;
        const int v = kChord[chord] + step * (2 << chord);
        return float ((s & 0x80) ? v : -v) / 8031.0f;
    }

    // Filtros de reconstruccion (dmx.cpp): ~10 kHz y ~16 kHz
    constexpr float FLOW[12]  = { 6.8e3f, 6.2e3f, 0.01e-6f, 0.0047e-6f, 9.1e3f, 9.1e3f, 0.01e-6f, 560e-12f, 5.1e3f, 5.1e3f, 0.047e-6f, 200e-12f };
    constexpr float FHIGH[12] = { 4.7e3f, 4.7e3f, 0.01e-6f, 0.0047e-6f, 5.6e3f, 5.6e3f, 0.01e-6f, 560e-12f, 3.3e3f, 3.3e3f, 0.047e-6f, 200e-12f };

    VoiceConfig mk (float c2, float c3, float r12, float r17, bool split, bool multi, bool pitch,
                    VoiceConfig::Decay d, VoiceConfig::Early e, const float* f)
    {
        VoiceConfig c { c2, c3, r12, r17, split, multi, pitch, d, e, {} };
        std::memcpy (c.f, f, sizeof (c.f));
        return c;
    }
    using D = VoiceConfig::Decay;
    using E = VoiceConfig::Early;
    // Configuracion de cada tarjeta (valores de dmx.cpp; R12/R17 segun el esquema de 1983)
    const VoiceConfig* configs()
    {
    static const VoiceConfig kConfigs[DmxMachine::numVoices] = {
        mk (uF (0.0033f), uF (3.3f), 750.0f, 47.0f, false, false, false, D::enabled, E::enabled, FLOW),             // bombo
        mk (uF (0.0022f), 0.0f, k (1.5f), 15.0f, false, false, false, D::disabled, E::enabledOnTr1, FHIGH),         // caja
        mk (uF (0.0033f), uF (2.2f), k (6.8f), 100.0e6f, false, false, false, D::enabledOnTr12, E::enabledOnTr1, FHIGH), // charles
        mk (uF (0.0033f), uF (6.8f), k (33.0f), k (18.0f), false, false, true, D::enabled, E::enabled, FLOW),       // toms 1-3
        mk (uF (0.0033f), uF (6.8f), k (33.0f), k (18.0f), false, false, true, D::enabled, E::enabled, FLOW),       // toms 4-6
        mk (uF (0.0033f), 0.0f, k (1.5f), 30.0f, true, false, false, D::disabled, E::enabledOnTr1, FHIGH),          // perc 1
        mk (uF (0.0047f), 0.0f, k (1.5f), 30.0f, true, false, false, D::disabled, E::enabledOnTr1, FLOW),           // perc 2
        mk (uF (0.0033f), 0.0f, 680.0f, 100.0f, true, true, false, D::disabled, E::enabledOnTr1, FHIGH),            // platillos
    };
    return kConfigs;
    }

    // Resistencias de mezcla izquierda/derecha (placa de interruptores) y metronomo al final
    constexpr float kMixR[DmxMachine::numVoices + 1][2] = {
        { 10e3f, 10e3f }, { 8.2e3f, 20e3f }, { 20e3f, 8.2e3f }, { 6.8e3f, 100e3f }, { 100e3f, 6.8e3f },
        { 6.8e3f, 100e3f }, { 100e3f, 6.8e3f }, { 8.2e3f, 20e3f }, { 10e3f, 10e3f } };
    constexpr int kVoiceToFader[DmxMachine::numVoices + 1] = { 0, 1, 2, 3, 4, 6, 7, 5, 8 };

    // DL1414: tabla de segmentos (dl1416.cpp), caracteres 0x20-0x5F
    constexpr uint16_t kSeg[64] = {
        0x0000, 0x2421, 0x0480, 0x0f3c, 0x0fbb, 0x5f99, 0xa579, 0x4000, 0xc000, 0x3000, 0xff00, 0x0f00, 0x1000, 0x0300, 0x0020, 0x5000,
        0x0ce1, 0x0c00, 0x0561, 0x0d21, 0x0d80, 0x09a1, 0x09e1, 0x0c01, 0x0de1, 0x0da1, 0x0021, 0x1001, 0x5030, 0x0330, 0xa030, 0x0a07,
        0x097f, 0x03cf, 0x0e3f, 0x00f3, 0x0c3f, 0x01f3, 0x01c3, 0x02fb, 0x03cc, 0x0c33, 0x0c63, 0xc1c0, 0x00f0, 0x60cc, 0xa0cc, 0x00ff,
        0x03c7, 0x80ff, 0x83c7, 0x03bb, 0x0c03, 0x00fc, 0x50c0, 0x90cc, 0xf000, 0x6800, 0x5033, 0x00e1, 0xa000, 0x001e, 0x9000, 0x0030 };
}

// ============================================================================ tarjeta de voz
double VoiceCard::Biquad::run (double x)
{
    const double y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
}

void VoiceCard::setupFilters (double rate)
{
    filtRate = rate;
    for (int i = 0; i < 3; ++i)
    {
        const double r1 = cfg.f[i * 4], r2 = cfg.f[i * 4 + 1], c1 = cfg.f[i * 4 + 2], c2 = cfg.f[i * 4 + 3];
        const double rc = std::sqrt (r1 * r2 * c1 * c2);
        const double fc = 1.0 / (2.0 * kPi * rc), q = rc / (c2 * (r1 + r2));
        const double K = std::tan (kPi * std::min (fc, rate * 0.49) / rate), n = 1.0 / (1.0 + K / q + K * K);
        auto& b = filt[i];
        b.b0 = K * K * n; b.b1 = 2.0 * b.b0; b.b2 = b.b0;
        b.a1 = 2.0 * (K * K - 1.0) * n; b.a2 = (1.0 - K / q + K * K) * n;
        b.z1 = b.z2 = 0.0;
    }
}

void VoiceCard::configure (const VoiceConfig& c)
{
    cfg = c;
    // variaciones de la tension de control del 555 (afinacion)
    constexpr float VD = 0.48f, R555 = 5.0e3f, R5 = 3.3e3f;
    cv.assign (1, VCC * 2.0f / 3.0f);
    if (cfg.pitchControl)
    {
        const float alpha = 1.0f + cfg.r12 / cfg.r17;
        cv.push_back ((alpha * R5 + cfg.r12) * (2 * VCC - 3 * VD) / (3 * alpha * R5 + 3 * cfg.r12 + 2 * alpha * R555) + VD);
        cv.push_back ((R5 + cfg.r12) * (2 * VCC - 3 * VD) / (3 * R5 + 3 * cfg.r12 + 2 * R555) + VD);
        cv.push_back (cv[0]);
    }
    sampleT.assign (cv.size(), 1.0 / 27000.0);
    // variaciones de ganancia (corriente de referencia del DAC) y de la caida
    constexpr float VDg = 0.6f, R8 = 2.7e3f, R9 = 5.6e3f, maxIref = VCC / (R8 + R9);
    const float r12 = cfg.r12, r17 = cfg.r17;
    iref.assign (1, maxIref);
    if (! cfg.pitchControl)
    {
        iref.push_back ((r12 * r17 * VCC + R8 * r12 * VDg + R8 * r17 * VDg) / ((R8 * r12 * r17) + (r12 * r17 * R9) + (R8 * r17 * R9) + (R8 * r12 * R9)));
        iref.push_back ((r12 * VCC + R8 * VDg) / (r12 * R8 + R8 * R9 + r12 * R9));
        iref.push_back (iref[0]);
    }
    decayR.clear();
    hasEg = cfg.decay != VoiceConfig::Decay::disabled && cfg.c3 > 0.0f;
    if (hasEg)
    {
        decayR.push_back (R8 + R9);
        if (! cfg.pitchControl)
        {
            decayR.push_back (R8 + par3 (R9, r12, r17));
            decayR.push_back (R8 + par2 (R9, r12));
            decayR.push_back (R8 + R9);
        }
    }
    filtRate = 0.0;
    reset();
}

void VoiceCard::reset()
{
    mode = 0;
    decaying = false;
    counting = false;
    counter = 0;
    egV = 0.0f;
    computePitch();
}

void VoiceCard::computePitch()
{
    constexpr float R3 = 1.0e3f, R4 = 10.0e3f, T1MAX = 10.0e3f;
    const float rCharge = t1 * T1MAX / 100.0f + R4;
    const float rcCharge = rCharge * cfg.c2;
    const float rcDis = par2 (rCharge, R3) * cfg.c2;
    const float veDis = VCC * divider (rCharge, R3);
    for (size_t i = 0; i < sampleT.size(); ++i)
    {
        const float c = cv[i], h = 0.5f * c;
        const float tHigh = -rcCharge * std::log ((VCC - c) / (VCC - h));
        const float tLow = -rcDis * std::log ((veDis - h) / (veDis - c));
        sampleT[i] = double (tHigh + tLow);
    }
    selectPitch();
}

void VoiceCard::selectPitch()
{
    period = (cfg.pitchControl && mode > 0) ? sampleT[(size_t) mode] : sampleT[cfg.pitchControl ? 3 : 0];
    if (! (period > 1.0e-6)) period = 1.0 / 27000.0;   // nunca 0 ni NaN
}

void VoiceCard::setPitchAdj (int pct)
{
    t1 = std::clamp (pct, 0, 100);
    computePitch();
}

void VoiceCard::trigger (bool tr0, bool tr1)
{
    if (tr1 && tr0) mode = 3;
    else if (tr1) mode = 2;
    else if (tr0) mode = 1;
    else return;
    counter = 0;
    counting = true;
    decaying = false;
    if (cfg.pitchControl) selectPitch();
    const float ir = (! cfg.pitchControl) ? iref[(size_t) mode] : iref[0];
    if (hasEg) { egV = ir; egTarget = ir; }
    else fixedIref = ir;
}

bool VoiceCard::decayEnabled() const
{
    switch (cfg.decay)
    {
        case VoiceConfig::Decay::enabled: return true;
        case VoiceConfig::Decay::enabledOnTr12: return mode == 1 || mode == 2;
        default: return false;
    }
}

bool VoiceCard::earlyDecayEnabled() const
{
    return cfg.early == VoiceConfig::Early::enabled || mode == 1;
}

void VoiceCard::clockTick()
{
    if (! counting) return;
    ++counter;
    // El contador recorre la ROM (o media ROM si tiene dos sonidos). Las tarjetas "Mark II" admiten
    // EPROM de 8 KB: el largo sale del tamano de la ROM del usuario.
    const uint32_t romSize = (uint32_t) rom.size();
    const uint32_t maxCount = cfg.splitRom ? romSize / 2 : romSize;
    if (counter >= maxCount) { counter = 0; counting = false; }
    const uint32_t offset = (cfg.splitRom && mode != 3) ? maxCount : 0;
    const uint32_t idx = counter + offset;
    dacY = idx < romSize ? dacValue (rom[idx]) : 0.0f;

    constexpr uint32_t EARLY = 1u << 6, LATE = 1u << 10;
    if (! decaying && decayEnabled() && hasEg && ((earlyDecayEnabled() && counter >= EARLY) || counter >= LATE))
    {
        decaying = true;
        egRc = (decayR.size() > 1 ? decayR[(size_t) mode] : decayR[0]) * cfg.c3;
        egTarget = 0.0f;
    }
}

float VoiceCard::process (double dt)
{
    if (filtRate != 1.0 / dt) setupFilters (1.0 / dt);
    if (rom.empty()) return 0.0f;
    phase += dt;
    while (phase >= period) { phase -= period; clockTick(); }
    float gain = fixedIref;
    if (hasEg)
    {
        if (decaying) egV = egTarget + (egV - egTarget) * std::exp (float (-dt) / egRc);
        gain = egV;
    }
    // salida en tension del AM6070 (R16 = R11 = 2,4 k, fondo de escala x3,8)
    const float y = dacY * 2.4e3f * 3.8f * gain;
    double s = y;
    for (auto& f : filt) s = f.run (s);
    return float (s);
}

// ============================================================================ la maquina
const char* DmxMachine::voiceName (int v)
{
    static const char* n[] = { "Bass", "Snare", "Hi-Hat", "Tom 1-3", "Tom 4-6", "Perc 1", "Perc 2", "Cymbal" };
    return v >= 0 && v < numVoices ? n[v] : "";
}

uint16_t DmxMachine::segments (char c)
{
    const int i = (int) (unsigned char) c & 0x7f;
    return (i >= 0x20 && i < 0x60) ? kSeg[i - 0x20] : 0;
}

DmxMachine::DmxMachine()
{
    rom.assign (0x2000, 0xff);
    ram.assign (0x2000, 0);
    for (int v = 0; v < numVoices; ++v) voices[(size_t) v].configure (configs()[v]);
    display.fill (' ');
    reset();
}

bool DmxMachine::loadSystem (const std::vector<uint8_t>& u18, const std::vector<uint8_t>& u17)
{
    if (u18.size() != 0x1000) return false;
    rom.assign (0x2000, 0xff);
    std::copy (u18.begin(), u18.end(), rom.begin());
    if (u17.size() == 0x1000) std::copy (u17.begin(), u17.end(), rom.begin() + 0x1000);
    return true;
}

void DmxMachine::reset()
{
    cpu.reset();
    irq = false;
    timerPreset = 0xff; timerEnabled = true; timerValue = 0xff; timerOut = 1; ffClock = 0; timerDiv = 0;
    metOn = metMix = metHigh = false;
    for (auto& v : voices) v.reset();
    for (int v = 0; v < numVoices; ++v) voices[(size_t) v].setPitchAdj (100 - pitchAdj[(size_t) v]);
    for (int i = 0; i <= numVoices; ++i) updateMix (i);
    updateMaster();
    hpX.fill (0.0f); hpY.fill (0.0f);
}

uint8_t DmxMachine::memRead (uint16_t a)
{
    a &= 0x3fff;
    return a < 0x2000 ? rom[a] : ram[a - 0x2000];
}

void DmxMachine::memWrite (uint16_t a, uint8_t v)
{
    a &= 0x3fff;
    if (a >= 0x2000) ram[a - 0x2000] = v;
}

uint8_t DmxMachine::ioRead (uint16_t port)
{
    const int p = port & 0x07;
    if (p <= 5) return buttons[(size_t) p];      // ~entrada activa a nivel bajo = 1 si esta pulsada
    if (p == 6) return 0xff;                     // disparos externos: ninguno
    // casete y conmutadores: CASEN*, START*, NEXT, TSYN* y PROT* en reposo (1); PROT* = 0 protege la memoria
    return uint8_t (0xf8 & (memoryProtect ? 0x7f : 0xff));
}

void DmxMachine::ioWrite (uint16_t port, uint8_t v)
{
    const int p = port & 0x7f;
    if (p < 0x10)
    {
        // 4 DL1414 de derecha a izquierda; dentro de cada uno, digitos de derecha a izquierda
        const int pos = 15 - p;
        const char c = char (v & 0x7f);
        if (display[(size_t) pos] != c) { display[(size_t) pos] = c; ++displaySerial; }
        return;
    }
    switch (p & 0x70)
    {
        case 0x10: genTrigger (0, v); break;
        case 0x20: genTrigger (1, v); break;
        case 0x30: timerPreset = v; break;
        case 0x40: metOn = true; metLeft = 0.001; break;          // pulso de 1 ms
        case 0x50: timerEnabled = (v >> 2) & 1; metHigh = (v >> 4) & 1; break;
        case 0x60: metMix = v & 1; break;
        default: break;
    }
}

void DmxMachine::genTrigger (int group, uint8_t data)
{
    static constexpr int map[2][numVoices] = { { 0, 2, 4, 6, 1, 3, 5, 7 }, { 8, 14, 10, 12, 9, 15, 11, 13 } };
    if (data == 0) return;
    bool tr[2 * numVoices] = {};
    for (int i = 0; i < numVoices; ++i)
        if ((data >> i) & 1) tr[map[group][i]] = true;
    for (int i = 0; i < numVoices; ++i)
        if (tr[2 * i] || tr[2 * i + 1]) { voices[(size_t) i].trigger (tr[2 * i], tr[2 * i + 1]); ++triggerCount; newTriggers |= uint8_t (1 << i); lastVariant[(size_t) i] = uint8_t ((tr[2 * i] ? 1 : 0) | (tr[2 * i + 1] ? 2 : 0)); }
}

void DmxMachine::refreshIntFlipflop()
{
    const int clk = timerOut ? 0 : 1;
    if (! ffClock && clk) irq = true;
    ffClock = clk;
}

void DmxMachine::tick()
{
    // 40103 a CPU/256: cuenta hacia abajo desde el valor del puerto 0x30 e interrumpe al llegar a 0 (tempo)
    if (++timerDiv < 256) return;
    timerDiv = 0;
    if (! timerEnabled) return;
    if (timerValue <= 0)
    {
        timerValue = timerPreset == 0 ? 256 : timerPreset;
        timerOut = 1;
        refreshIntFlipflop();
        return;
    }
    if (--timerValue <= 0) { timerOut = 0; refreshIntFlipflop(); }
}

void DmxMachine::updateMix (int voice)
{
    constexpr float PMAX = 10e3f, VC_R21 = 47.0f, VC_C10 = 33e-6f, PB_C24 = 6.8e-6f, RFB = 27e3f;
    const int pct = faders[(size_t) kVoiceToFader[voice]];
    const float rBottom = float (PMAX * potLaw (pct / 100.0));
    const float rTop = PMAX - rBottom;
    const float rL = kMixR[voice][0], rR = kMixR[voice][1];
    const float rGnd = par3 (std::max (rBottom, 1.0e-3f), rL, rR);
    const float extra = voice == numVoices ? 0.0f : VC_R21;
    const float vPot = divider (rTop + extra, rGnd);
    gainL[(size_t) voice] = -vPot * RFB / rL;
    gainR[(size_t) voice] = -vPot * RFB / rR;
    const float rcR = extra + rTop + rGnd, rcC = voice == numVoices ? PB_C24 : VC_C10;
    hpA[(size_t) voice] = float (rcR * rcC / (rcR * rcC + 1.0 / kRate));   // pasa-altos de una etapa
}

void DmxMachine::updateMaster()
{
    master = float (0.04 * potLaw (faders[9] / 100.0));
}

void DmxMachine::setFader (int p, int pct)
{
    faders[(size_t) p] = std::clamp (pct, 0, 100);
    if (p == 9) { updateMaster(); return; }
    for (int v = 0; v <= numVoices; ++v)
        if (kVoiceToFader[v] == p) updateMix (v);
}

void DmxMachine::setPitch (int voice, int pct)
{
    pitchAdj[(size_t) voice] = std::clamp (pct, 0, 100);
    voices[(size_t) voice].setPitchAdj (100 - pitchAdj[(size_t) voice]);
}

void DmxMachine::step (float out[10])
{
    constexpr double dt = 1.0 / kRate;
    cycleAcc += kCpuHz / kRate;
    const auto n = (uint64_t) cycleAcc;
    cycleAcc -= (double) n;
    cpu.run (n);

    float l = 0.0f, r = 0.0f;
    for (int v = 0; v <= numVoices; ++v)
    {
        float x;
        if (v < numVoices) { x = voices[(size_t) v].process (dt); out[2 + v] = x * 0.06f; }
        else
        {
            // metronomo (ECO 304): pulso de ~2,5 V o ~1,25 V, mezclado solo si el sistema lo pide (al grabar)
            x = (metOn && metMix) ? (metHigh ? 1.0f : 0.5f) : 0.0f;
            if (metOn && (metLeft -= dt) <= 0.0) metOn = false;
        }
        const size_t i = (size_t) v;
        const float y = hpA[i] * (hpY[i] + x - hpX[i]);
        hpX[i] = x; hpY[i] = y;
        l += y * gainL[i];
        r += y * gainR[i];
    }
    out[0] = l * master;
    out[1] = r * master;
}
} // namespace xs81
