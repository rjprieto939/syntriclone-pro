#include "core/Sp12Machine.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace sp12
{
Sp12Machine::Sp12Machine()
{
    sliders.fill (0);
    soundMem.assign (8u << 16, 0x800);
    reset();
}

bool Sp12Machine::loadRoms (const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
{
    if (a.size() != romA.size() || b.size() != romB.size()) return false;
    std::copy (a.begin(), a.end(), romA.begin());
    std::copy (b.begin(), b.end(), romB.begin());
    return true;
}

bool Sp12Machine::loadSoundRoms (const std::vector<uint8_t> ms[4], const std::vector<uint8_t> ls[2])
{
    for (int i = 0; i < 4; ++i) if (ms[i].size() != 32768) return false;
    for (int i = 0; i < 2; ++i) if (ls[i].size() != 32768) return false;
    for (int bank = 0; bank < 2; ++bank)
    {
        for (uint32_t n = 0; n < 65536; ++n)
        {
            const uint8_t hi = ms[bank * 2 + (n >> 15)][n & 0x7fff];
            const uint8_t lsb = ls[bank][n >> 1];
            const uint8_t lo = (n & 1) ? uint8_t (lsb >> 4) : uint8_t (lsb & 0x0f);
            soundMem[(size_t) (bank << 16 | n)] = uint16_t (hi << 4 | lo);
        }
        bankIsRom[(size_t) bank] = true;
    }
    return true;
}

void Sp12Machine::reset()
{
    ctc.reset();
    sio.reset();
    lcd.reset();
    cpu.reset();
}

void Sp12Machine::startVoice (int v)
{
    auto& vo = voices[(size_t) v];
    vo.addr = voiceRegs[(size_t) (v * 8 + 3)];
    vo.count = voiceRegs[(size_t) (v * 8 + 0)];
    vo.phase = 0;
    vo.startAddr = vo.addr;
    if (vo.count < 0xff00) { ++voiceStarts; newStarts |= uint8_t (1 << (v & 7)); }   // disparo de verdad (no la escritura de "parar")
    vo.resolve = true;
    vo.repl.reset();
    vo.replPos = 0;
    vo.active = true;   // un contador casi lleno (la escritura previa de "parar") suena solo unas muestras
    if (v >= 2) vo.env = 1.0f;
}

void Sp12Machine::step (float ch[8])
{
    cpu.run (kCyclesPerSample);
    // metronomo: el monoestable del clic (un golpe corto y seco)
    metronome = 0.0f;
    if (clickPos >= 0)
    {
        const float t = float (clickPos) / float (kSampleRate);
        metronome = std::sin (2.0f * 3.14159265f * 1800.0f * t) * std::exp (-t * 450.0f);
        if (++clickPos > (int) (kSampleRate * 0.03)) clickPos = -1;
    }
    for (int v = 0; v < 8; ++v)
    {
        auto& vo = voices[(size_t) v];
        float x = 0.0f;
        if (vo.active)
        {
            const uint32_t bank = levels[(size_t) v] & 7;
            const float gain = float (levels[(size_t) v] >> 3) / 31.0f;
            const double rate = double (voiceRegs[(size_t) (v * 8 + 4)] >> 8) / 127.0;
            if (vo.resolve)
            {
                vo.resolve = false;
                const uint32_t key = (bank << 16) | vo.startAddr;
                if (pendingCapture != nullptr && vo.count < 0xff00)   // un disparo de verdad, no la escritura de "parar"
                {
                    replacements[key] = std::move (pendingCapture);
                    pendingCapture.reset();
                    lastCapturedKey = key;
                }
                if (auto it = replacements.find (key); it != replacements.end() && vo.count < 0xff00) vo.repl = it->second;
            }
            if (vo.repl != nullptr)
            {
                const auto i = (size_t) vo.replPos;
                if (i < vo.repl->size()) x = (*vo.repl)[i] * gain;
                vo.replPos += rate;
                if ((size_t) vo.replPos >= vo.repl->size()) { vo.active = false; vo.repl.reset(); }
            }
            else
            {
            const uint16_t w = (bank == 0 || bank == 1 || bank >= 6) ? soundMem[(bank << 16) | vo.addr] : 0x800;
            x = (float (w) - 2048.0f) / 2048.0f * gain;
            // salto de muestras (sin interpolar), como el hardware
            vo.phase += rate;
            }
            while (vo.repl == nullptr && vo.phase >= 1.0 && vo.active)
            {
                vo.phase -= 1.0;
                ++vo.addr;
                if (++vo.count == 0)
                {
                    const uint16_t loopCount = voiceRegs[(size_t) (v * 8 + 2)];
                    if (loopCount == 0xfffd) vo.active = false;
                    else { vo.addr = voiceRegs[(size_t) (v * 8 + 3)]; vo.count = loopCount; }
                }
            }
        }
        if (v < 2)
        {
            // canales 1-2: VCA + filtro de 4 polos SSM2044 que sigue a la envolvente
            const uint8_t tc = v == 0 ? decayTc[0] : decayTc[1];
            const float decaySeconds = 0.05f + float (tc) / 255.0f * 2.5f;
            vo.env *= std::exp (-1.0f / (decaySeconds * float (kSampleRate) * 0.25f));
            x *= vo.env;
            const float fc = 300.0f + 11000.0f * vo.env;
            const float g = 1.0f - std::exp (-2.0f * 3.14159265f * fc / float (kSampleRate));
            float in = x - 0.35f * vo.lp[3];
            for (auto& st : vo.lp) { st += g * (in - st); in = st; }
            x = vo.lp[3];
        }
        else if (v < 6)
        {
            // canales 3-6: filtro fijo de 2 polos
            const float g = 0.62f;
            vo.lp[0] += g * (x - vo.lp[0]);
            vo.lp[1] += g * (vo.lp[0] - vo.lp[1]);
            x = vo.lp[1];
        }
        vo.out = x;
        ch[v] = x;
    }
}

std::vector<uint8_t> Sp12Machine::saveMemory() const
{
    std::vector<uint8_t> d (ram.begin(), ram.end());
    for (uint32_t bank = 6; bank < 8; ++bank)
        for (uint32_t n = 0; n < 65536; ++n)
        {
            const uint16_t w = soundMem[(bank << 16) | n];
            d.push_back (uint8_t (w));
            d.push_back (uint8_t (w >> 8));
        }
    return d;
}

bool Sp12Machine::loadMemory (const std::vector<uint8_t>& d)
{
    if (d.size() != ram.size() + 2 * 65536 * 2) return false;
    std::copy (d.begin(), d.begin() + (std::ptrdiff_t) ram.size(), ram.begin());
    size_t o = ram.size();
    for (uint32_t bank = 6; bank < 8; ++bank)
        for (uint32_t n = 0; n < 65536; ++n, o += 2)
            soundMem[(bank << 16) | n] = uint16_t (d[o] | d[o + 1] << 8);
    return true;
}

uint8_t Sp12Machine::memRead (uint16_t a)
{
    if (a < 0x4000) return romA[a];
    if (a < 0x6000) return romB[a - 0x4000];
    return ram[a - 0x6000];
}

void Sp12Machine::memWrite (uint16_t a, uint8_t v)
{
    if (a >= 0x6000) ram[a - 0x6000] = v;
}

uint8_t Sp12Machine::interruptVector()
{
    if (ctc.pending()) return ctc.acknowledge();
    if (sio.pending()) return sio.acknowledge();
    return 0xff;
}

uint8_t Sp12Machine::ioRead (uint16_t p16)
{
    const uint8_t p = uint8_t (p16);
    ++ioReads[p];
    if (p >= 0x48 && p <= 0x4b) return ctc.read (p - 0x48);
    if (p >= 0x50 && p <= 0x53) return (p & 1) ? sio.readControl ((p >> 1) & 1) : sio.readData ((p >> 1) & 1);
    if ((p & 0xec) == 0xa0)   // 0xA0-0xA3 (y espejos)
    {
        if ((p & 3) == 2) return lcd.status();
        if ((p & 3) == 3) return lcd.readData();
        return 0xff;
    }
    if (p == 0x58) return uint8_t (~keyRows[row & 7]);   // activo en bajo
    if (p == 0xc0) return sliders[adcChannel & 7];
    if (p == 0x41 || p == 0x40)
    {
        const uint32_t bank = (cpuAddress() >> 16) & 7;
        if (bank >= 2 && bank <= 5) return 0xff;   // banco vacio (sin RAM instalada)
    }
    if (p == 0x41) return uint8_t (soundMem[cpuAddress()] >> 4);
    if (p == 0x40)
    {
        // como la ROM LS: un byte con los 4 bits bajos de la muestra par (abajo) y de la impar (arriba)
        const uint32_t even = cpuAddress() & ~1u;
        return uint8_t ((soundMem[even] & 0x0f) | ((soundMem[even | 1] & 0x0f) << 4));
    }
    return 0xff;
}

void Sp12Machine::ioWrite (uint16_t p16, uint8_t v)
{
    const uint8_t p = uint8_t (p16);
    ++ioWrites[p];
    if (logWrites && writeLog.size() < 200000) writeLog.push_back ({ p, v });
    if (p >= 0x48 && p <= 0x4b)
    {
        // las constantes de tiempo de los canales 1 y 2 del CTC fijan el decaimiento de los canales 1 y 2
        ctc.write (p - 0x48, v);
        return;
    }
    if (p >= 0x50 && p <= 0x53) { if (p & 1) sio.writeControl ((p >> 1) & 1, v); else sio.writeData ((p >> 1) & 1, v); return; }
    if ((p & 0xec) == 0xa0) { if ((p & 3) == 0) lcd.command (v); else if ((p & 3) == 1) lcd.data (v); return; }
    if (p >= 0x80 && p <= 0x87) { levels[p - 0x80] = v; return; }
    if (p == 0x41 || p == 0x40)
    {
        const uint32_t a = cpuAddress();
        const uint32_t bank = (a >> 16) & 7;
        if (bankIsRom[bank] || (bank >= 2 && bank <= 5)) return;   // ROM o banco que no existe
        if (p == 0x41) soundMem[a] = uint16_t ((soundMem[a] & 0x0f) | (v << 4));
        else
        {
            const uint32_t even = a & ~1u;
            soundMem[even] = uint16_t ((soundMem[even] & 0xff0) | (v & 0x0f));
            soundMem[even | 1] = uint16_t ((soundMem[even | 1] & 0xff0) | (v >> 4));
        }
        return;
    }
    if (p == 0x88)
    {
        // bits 5 / 4 a cero: disparo de la envolvente de los canales 1 / 2
        if ((lastPort88 & 0x20) && ! (v & 0x20)) voices[0].env = 1.0f;
        if ((lastPort88 & 0x10) && ! (v & 0x10)) voices[1].env = 1.0f;
        // bit 7: pulso del metronomo (el sistema lo sube durante un tic de 1,2 ms en cada golpe)
        if (! (lastPort88 & 0x80) && (v & 0x80) && cpu.totalCycles() - lastClickCycle > 66000) { clickPos = 0; ++clickCount; lastClickCycle = cpu.totalCycles(); }
        lastPort88 = v;
        led88 = v; row = v & 7;
        return;
    }
    if (p == 0x8c) { led8c = v; return; }
    if (p == 0x90) { led90 = v; return; }
    if (p == 0x94) { voiceSelect = v & 0x3f; return; }
    if (p == 0x98) { voiceRegs[voiceSelect] = uint16_t ((voiceRegs[voiceSelect] & 0xff00) | v); return; }
    if (p == 0x9c)
    {
        voiceRegs[voiceSelect] = uint16_t ((voiceRegs[voiceSelect] & 0x00ff) | (v << 8));
        if ((voiceSelect & 7) == 0) startVoice (voiceSelect >> 3);
        return;
    }
    if (p == 0xc0) { adcChannel = v & 7; return; }
}
}
